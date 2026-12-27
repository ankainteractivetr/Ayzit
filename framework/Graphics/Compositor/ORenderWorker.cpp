/*

MIT License

Copyright (c) 2026 AnkA Interactive

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

*/


#include "pch.h"
#include "ORenderWorker.hpp"
#include "OD2DCompositor.hpp"
#include "OSharedFrameRing.hpp"
#include "OFrameMailbox.hpp"
#include "IHudSource.hpp"
#include "framework/Graphics/Renderer/O3DRenderer.hpp"
#include "framework/Graphics/D3D12/OD3D12Context.hpp"
#include "framework/System/Time/OFrameRateCounter.hpp"
#include "framework/System/Time/OHighResolutionTimerScope.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>

using namespace anka::Graphics::Compositor;

using anka::Graphics::Renderer::O3DRenderer;
using anka::Graphics::Renderer::RenderView;
using anka::Graphics::D3D12::OD3D12Context;
using ModelData = anka::Graphics::Model::Model;


namespace
{
   // Parks the worker (sets the flag true) when it leaves run() by any path, so a beginReconfigure()
   // waiter on the UI thread is always released even when the loop bailed on a lost device.
   struct OParkOnExit
   {
      std::atomic<bool>& m_parked;
      ~OParkOnExit() noexcept { m_parked.store(true); }
   };
}


// -----------------------------------------------------------------------------
// ORenderWorker::Impl Definition
// -----------------------------------------------------------------------------
struct ORenderWorker::Impl
{
   O3DRenderer&    m_renderer;
   OD3D12Context&  m_context;
   OD2DCompositor& m_compositor;
   IHudSource&     m_hud;          // composed on top of the scene each frame, on this thread

   std::mutex                  m_cvMutex;
   std::condition_variable_any m_cv;
   std::atomic<bool>           m_windowActive {false};
   std::atomic<bool>           m_pauseRequested {false};
   std::atomic<bool>           m_parked {true};
   std::atomic<bool>           m_deviceRemoved {false};

   // The TRUE render rate: ticked once per submitted frame on this thread, published as a
   // plain number the UI thread reads (the counter itself is not thread-safe, so it stays
   // worker-private and only the resulting fps crosses the boundary).
   anka::System::Time::OFrameRateCounter m_fpsCounter;
   std::atomic<double>                   m_renderFps {0.0};

   std::mutex                              m_inputLock;
   RenderView                              m_view {};
   int                                     m_clip {-1};
   double                                  m_time {0.0};
   std::shared_ptr<const ModelData>        m_pendingModel;
   bool                                    m_modelDirty {false};

   // Submitted vs. presented model counts; unequal while a model is still on its way to
   // the screen. Counted (not a flag) so a model submitted mid-upload stays pending.
   std::atomic<std::uint64_t> m_modelsSubmitted {0};
   std::atomic<std::uint64_t> m_modelsPresented {0};
   std::uint64_t              m_modelsApplied {0};   // worker-private

   std::jthread m_thread;   // declared last: joined first on destruction

   Impl(O3DRenderer& renderer, OD3D12Context& context, OD2DCompositor& compositor, IHudSource& hud) :
      m_renderer {renderer}, m_context {context}, m_compositor {compositor}, m_hud {hud}
   {}

   //
   // Lifecycle + intent (UI thread)
   //

   void start(void)
   {
      if (m_thread.joinable())
         return;

      m_thread = std::jthread {[this](std::stop_token token) { run(token); }};
   }

   void stop(void)
   {
      if (!m_thread.joinable())
         return;

      m_thread.request_stop();
      m_cv.notify_all();
      m_thread.join();
   }

   void setWindowActive(bool active)
   {
      m_windowActive.store(active);
      m_cv.notify_all();
   }

   void submitView(const RenderView& view)
   {
      const std::lock_guard<std::mutex> lock {m_inputLock};
      m_view = view;
   }

   void submitAnimation(int clipIndex, double timeSeconds)
   {
      const std::lock_guard<std::mutex> lock {m_inputLock};
      m_clip = clipIndex;
      m_time = timeSeconds;
   }

   void submitModel(std::shared_ptr<const ModelData> model)
   {
      {
         const std::lock_guard<std::mutex> lock {m_inputLock};
         m_pendingModel = std::move(model);
         m_modelDirty = true;
         m_modelsSubmitted.fetch_add(1);
      }

      // Pass through the gate's mutex so the wake can't slip between its check and its wait.
      { const std::lock_guard<std::mutex> lock {m_cvMutex}; }
      m_cv.notify_all();
   }

   bool modelPending(void) const
   {
      return m_modelsPresented.load() != m_modelsSubmitted.load();
   }

   // An inactive window normally parks the worker, but a model dropped from Explorer (which
   // keeps the focus) must still reach the screen, so a pending one keeps it running.
   bool wantsFrames(void) const
   {
      return m_windowActive.load() || modelPending();
   }

   void beginReconfigure(void)
   {
      if (!m_thread.joinable() || m_deviceRemoved.load())   // a dead/lost worker never re-parks; don't wait on it
         return;

      m_pauseRequested.store(true);
      m_cv.notify_all();

      // Bounded: the worker parks within a frame. The deviceRemoved guard is the escape hatch -- if the
      // worker dies on a lost device it never re-enters gate() to set m_parked, so without it this UI
      // thread spins forever.
      while (!m_parked.load() && !m_deviceRemoved.load())
         std::this_thread::sleep_for(std::chrono::milliseconds(1));
   }

   void endReconfigure(void)
   {
      m_pauseRequested.store(false);
      m_cv.notify_all();
   }

   //
   // Worker loop (the std::jthread)
   //

   // Park while inactive or reconfiguring; wakes on activity, resume, or stop. Returns
   // false only when stop was requested. condition_variable_any honors the stop_token.
   bool gate(std::stop_token token)
   {
      std::unique_lock<std::mutex> lock {m_cvMutex};
      m_parked.store(true);
      m_cv.wait(lock, token, [this] { return wantsFrames() && !m_pauseRequested.load(); });
      m_parked.store(false);

      return !token.stop_requested();
   }

   void applyPendingModel(void)
   {
      std::shared_ptr<const ModelData> model;
      {
         const std::lock_guard<std::mutex> lock {m_inputLock};
         if (!m_modelDirty)
            return;
         model = m_pendingModel;
         m_modelDirty = false;
         m_modelsApplied = m_modelsSubmitted.load();
      }

      model ? (void)m_renderer.setModel(*model) : m_renderer.clearModel();
   }

   void snapshotInput(RenderView& view, int& clip, double& time)
   {
      const std::lock_guard<std::mutex> lock {m_inputLock};
      view = m_view;
      clip = m_clip;
      time = m_time;
   }

   bool shouldBail(std::stop_token token) const
   {
      return token.stop_requested() || !wantsFrames() || m_pauseRequested.load();
   }

   // The next ring slot to render into, applying fence-gated back-pressure. Returns
   // nullopt to re-gate (stop / inactive / paused); a brief bounded wait when the
   // consumer is behind and no slot is free.
   std::optional<std::uint32_t> acquireSlot(std::stop_token token)
   {
      for (;;) {
         if (shouldBail(token))
            return std::nullopt;

         const std::optional<std::uint32_t> slot =
            m_compositor.ring().acquireWriteSlot(m_context.fence(), m_compositor.readFence());
         if (slot)
            return slot;

         std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
   }

   // Fold this frame into the render-rate meter and publish the result for the HUD.
   void tickFrameRate(void)
   {
      m_fpsCounter.tick();
      m_renderFps.store(m_fpsCounter.framesPerSecond(), std::memory_order_relaxed);
   }

   void produce(std::uint32_t slot, const RenderView& view, int clip, double time)
   {
      m_renderer.updateAnimation(clip, time);
      m_context.beginFrameForSlot(slot);
      m_renderer.recordScene(view, m_compositor.ring().rtv(slot));   // the chain owns binding + clear now

      std::uint64_t produceValue {0};
      {
         const std::lock_guard<std::mutex> lock {m_context.submissionMutex()};
         produceValue = m_context.closeExecuteAndSignalProduce();
      }

      publishFrame(slot, view, produceValue);
   }

   // Guard the slot (markPublished) BEFORE the ticket becomes visible, then publish. If
   // an earlier frame was dropped unclaimed, recycle its slot so the ring keeps N-1 slots
   // free (without this the pending flag leaks and the ring collapses to single-buffer).
   void publishFrame(std::uint32_t slot, const RenderView& view, std::uint64_t produceValue)
   {
      m_compositor.ring().markPublished(slot, produceValue);

      const FrameTicket ticket {slot, produceValue, view.viewportWidth, view.viewportHeight, m_compositor.generation()};
      const std::optional<std::uint32_t> dropped = m_compositor.mailbox().publish(ticket);

      if (dropped)
         m_compositor.ring().markSuperseded(*dropped);
   }

   void run(std::stop_token token)
   {
      winrt::init_apartment(winrt::apartment_type::multi_threaded);
      const anka::System::Time::OHighResolutionTimerScope timerScope;   // honor ms-scale waits
      const std::stop_callback wake {token, [this] { m_cv.notify_all(); }};

      // Release any beginReconfigure() waiter on every exit path (clean stop or device-lost). A worker
      // that left the loop will never re-enter gate() to set m_parked, so park here or the UI thread hangs.
      const OParkOnExit parkOnExit {m_parked};

      try {
         while (!token.stop_requested()) {
            if (!gate(token))
               break;

            applyPendingModel();

            RenderView view; int clip {-1}; double time {0.0};
            snapshotInput(view, clip, time);

            const std::optional<std::uint32_t> slot = acquireSlot(token);
            if (!slot)
               continue;

            produce(*slot, view, clip, time);
            tickFrameRate();   // the engine's render rate -- free-runs when vsync is off

            if (m_compositor.presentReady()) {   // vsync on blocks here (paces); off polls (engine runs flat out)
               m_compositor.composeAndPresent(m_hud);
               m_modelsPresented.store(m_modelsApplied);
            }
         }
      } catch (const winrt::hresult_error&) {
         m_deviceRemoved.store(true);   // exit cleanly; the UI thread recovers after join
      }

      winrt::uninit_apartment();
   }
};


// -----------------------------------------------------------------------------
// ORenderWorker Implementation
// -----------------------------------------------------------------------------
ORenderWorker::ORenderWorker(O3DRenderer& renderer, OD3D12Context& context, OD2DCompositor& compositor,
                             IHudSource& hud) :
   m_pImpl {std::make_unique<Impl>(renderer, context, compositor, hud)}
{}
// -----------------------------------------------------------------------------
ORenderWorker::~ORenderWorker() noexcept
{
   m_pImpl->stop();
}
// -----------------------------------------------------------------------------
void ORenderWorker::start(void)
{
   m_pImpl->start();
}
// -----------------------------------------------------------------------------
void ORenderWorker::stop(void)
{
   m_pImpl->stop();
}
// -----------------------------------------------------------------------------
void ORenderWorker::setWindowActive(bool active)
{
   m_pImpl->setWindowActive(active);
}
// -----------------------------------------------------------------------------
double ORenderWorker::renderFps(void) const
{
   return m_pImpl->m_renderFps.load(std::memory_order_relaxed);
}
// -----------------------------------------------------------------------------
void ORenderWorker::submitView(const RenderView& view)
{
   m_pImpl->submitView(view);
}
// -----------------------------------------------------------------------------
void ORenderWorker::submitAnimation(int clipIndex, double timeSeconds)
{
   m_pImpl->submitAnimation(clipIndex, timeSeconds);
}
// -----------------------------------------------------------------------------
void ORenderWorker::submitModel(std::shared_ptr<const ModelData> model)
{
   m_pImpl->submitModel(std::move(model));
}
// -----------------------------------------------------------------------------
bool ORenderWorker::modelPending(void) const
{
   return m_pImpl->modelPending();
}
// -----------------------------------------------------------------------------
void ORenderWorker::beginReconfigure(void)
{
   m_pImpl->beginReconfigure();
}
// -----------------------------------------------------------------------------
void ORenderWorker::endReconfigure(void)
{
   m_pImpl->endReconfigure();
}
// -----------------------------------------------------------------------------
bool ORenderWorker::deviceRemoved(void) const
{
   return m_pImpl->m_deviceRemoved.load();
}
// -----------------------------------------------------------------------------
