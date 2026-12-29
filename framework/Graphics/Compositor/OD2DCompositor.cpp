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
#include "OD2DCompositor.hpp"
#include "OD3D11On12Bridge.hpp"
#include "OSharedFrameRing.hpp"
#include "OFrameMailbox.hpp"
#include "OFramePacer.hpp"
#include "IHudSource.hpp"
#include "framework/Graphics/D3D12/OD3D12Context.hpp"

#include <algorithm>
#include <atomic>
#include <d3d11.h>
#include <d2d1_1.h>
#include <dxgi1_6.h>
#include <mutex>

using namespace anka::Graphics::Compositor;

using anka::Graphics::D3D12::OD3D12Context;


namespace
{
   long long counterFrequency(void)
   {
      LARGE_INTEGER frequency {};
      QueryPerformanceFrequency(&frequency);

      return frequency.QuadPart;
   }

   long long counterNow(void)
   {
      LARGE_INTEGER now {};
      QueryPerformanceCounter(&now);

      return now.QuadPart;
   }

   // Animations are promised at least 60 frames per second, whatever the display reports: a
   // 59.94 Hz mode calls itself "59" and would otherwise be fed one frame per second too few.
   constexpr unsigned int k_minimumPresentHz {60};

   // The current display's refresh rate (Hz), used to pace the vsync-off present off a clock.
   // EnumDisplaySettings is a plain Win32 query (no swap-chain state), so it stays correct
   // across window activation -- unlike the frame-latency waitable.
   unsigned int displayRefreshHz(void)
   {
      DEVMODEW mode {};
      mode.dmSize = sizeof(mode);

      const bool ok = EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode);
      return ok ? (std::max)(static_cast<unsigned int>(mode.dmDisplayFrequency), k_minimumPresentHz) : k_minimumPresentHz;
   }

   // The time from one vsync-off present to the next, in counter ticks.
   long long presentPeriodTicks(void)
   {
      return counterFrequency() / displayRefreshHz();
   }
}


// -----------------------------------------------------------------------------
// OD2DCompositor::Impl Definition
// -----------------------------------------------------------------------------
struct OD2DCompositor::Impl
{
   static constexpr std::uint32_t k_swapCount {2};                       // swap-chain back buffers
   static constexpr std::uint32_t k_ringCount {OSharedFrameRing::k_count};
   static constexpr DXGI_FORMAT   k_format    {DXGI_FORMAT_R8G8B8A8_UNORM};

   bool          m_initialized {false};
   std::uint32_t m_width {0};
   std::uint32_t m_height {0};

   OD3D11On12Bridge                   m_bridge;
   winrt::com_ptr<IDXGIFactory4>      m_factory;
   winrt::com_ptr<IDXGISwapChain3>    m_swapChain;
   winrt::com_ptr<ID3D12CommandQueue> m_queue;     // borrowed (add-ref'd) from the context
   ID3D12Device*                      m_device {nullptr};

   winrt::com_ptr<ID3D11Resource> m_wrappedBackBuffer[k_swapCount];
   winrt::com_ptr<ID2D1Bitmap1>   m_targetBitmap[k_swapCount];
   winrt::com_ptr<ID3D11Resource> m_wrappedScene[k_ringCount];
   winrt::com_ptr<ID2D1Bitmap1>   m_sceneBitmap[k_ringCount];

   OSharedFrameRing m_ring;       // the worker renders into these; the compositor reads
   OFrameMailbox    m_mailbox;    // worker -> compositor latest-wins handoff

   // The read fence the compositor signals after each compose, freeing the slot for the
   // worker (its back-pressure polls it). Distinct from the produce fence so a slot's
   // free-to-reuse can only be reached by a genuine read of that slot.
   winrt::com_ptr<ID3D12Fence> m_readFence;
   std::uint64_t               m_readFenceValue {0};
   std::atomic<std::uint64_t>  m_generation {0};      // bumped on resize; the worker stamps it
   std::atomic<bool>           m_deviceRemoved {false};   // set on a lost device; stops compositing

   // VSYNC on: present() uses Present(1) -- the driver paces the loop to the vertical blank.
   // VSYNC off: present() uses Present(0) and presentReady() spaces presents off a clock (one
   // per refresh period), so the engine free-runs and only ~refresh frames present. Both are
   // robust across window activation (Present(1) is the driver's own vsync; the clock is just QPC).
   std::atomic<bool>           m_vsync {false};

   // Clock pacing for the vsync-off present: one frame per display refresh on a fixed schedule
   // (used by the render thread; the UI thread re-tunes it only while that one is parked). A
   // clock can't be disrupted by window state, unlike a waitable.
   OFramePacer                 m_pacer;

   // Serializes the swap-chain calls that must not race across threads: the worker's Present
   // and the UI thread's SetMatrixTransform (DPI scale). DXGI gives no cross-thread guarantee.
   std::mutex                  m_swapChainMutex;

   OD3D12Context& ctx(void) const
   {
      return OD3D12Context::getInstance();
   }

   //
   // Bring-up
   //

   UINT factoryFlags(void) const
   {
#if defined(_DEBUG)
      return DXGI_CREATE_FACTORY_DEBUG;
#else
      return 0;
#endif
   }

   bool createDeviceObjects(void)
   {
      m_device = ctx().device();
      m_queue.copy_from(ctx().queue());

      winrt::check_hresult(CreateDXGIFactory2(factoryFlags(), IID_PPV_ARGS(m_factory.put())));
      winrt::check_hresult(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(m_readFence.put())));
      return m_bridge.initialize(m_device, m_queue.get());
   }

   DXGI_SWAP_CHAIN_DESC1 swapChainDesc(std::uint32_t width, std::uint32_t height) const
   {
      DXGI_SWAP_CHAIN_DESC1 desc {};
      desc.Width            = width;
      desc.Height           = height;
      desc.Format           = k_format;
      desc.BufferUsage      = DXGI_USAGE_RENDER_TARGET_OUTPUT;
      desc.BufferCount      = k_swapCount;
      desc.SwapEffect       = DXGI_SWAP_EFFECT_FLIP_DISCARD;
      desc.AlphaMode        = DXGI_ALPHA_MODE_IGNORE;
      desc.SampleDesc.Count = 1;

      return desc;
   }

   void createSwapChain(std::uint32_t width, std::uint32_t height)
   {
      const DXGI_SWAP_CHAIN_DESC1 desc = swapChainDesc(width, height);

      winrt::com_ptr<IDXGISwapChain1> chain;
      winrt::check_hresult(m_factory->CreateSwapChainForComposition(m_queue.get(), &desc, nullptr, chain.put()));
      m_swapChain = chain.as<IDXGISwapChain3>();
   }

   // Each swap-chain back buffer becomes a Direct2D target (D2D draws onto it). A wrap's
   // in-state is the state the resource really IS in when acquire() is called, not the one
   // Direct2D needs: 11-on-12 records the transitions from there itself. A back buffer
   // comes from Present and goes back to it.
   void wrapBackBuffers(void)
   {
      for (std::uint32_t i = 0; i < k_swapCount; ++i) {
         winrt::com_ptr<ID3D12Resource> backBuffer;
         winrt::check_hresult(m_swapChain->GetBuffer(i, IID_PPV_ARGS(backBuffer.put())));

         m_wrappedBackBuffer[i] = m_bridge.wrap(backBuffer.get(), D3D11_BIND_RENDER_TARGET,
            D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_PRESENT);
         m_targetBitmap[i] = m_bridge.bitmapFor(m_wrappedBackBuffer[i].get(), k_format, true);
      }
   }

   // Each ring slot becomes a Direct2D source. The worker leaves it in RENDER_TARGET (the
   // wrap's in-state) and expects it back like that (the out-state); in between, 11-on-12
   // turns it into a shader resource for D2D.
   void wrapRing(void)
   {
      for (std::uint32_t i = 0; i < k_ringCount; ++i) {
         m_wrappedScene[i] = m_bridge.wrap(m_ring.resource(i), D3D11_BIND_SHADER_RESOURCE,
            D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET);
         m_sceneBitmap[i] = m_bridge.bitmapFor(m_wrappedScene[i].get(), k_format, false);
      }
   }

   void wrapTargets(void)
   {
      wrapBackBuffers();
      wrapRing();
   }

   bool initialize(std::uint32_t width, std::uint32_t height)
   {
      if (m_initialized)
         return true;
      if (!createDeviceObjects())
         return false;

      createSwapChain(width, height);
      m_ring.rebuild(m_device, width, height);
      m_width = width;
      m_height = height;

      m_pacer.setPeriod(presentPeriodTicks());
      wrapTargets();
      m_deviceRemoved.store(false);
      m_initialized = true;
      return true;
   }

   //
   // Teardown + resize
   //

   void releaseWraps(void)
   {
      for (std::uint32_t i = 0; i < k_swapCount; ++i) {
         m_targetBitmap[i] = nullptr;
         m_wrappedBackBuffer[i] = nullptr;
      }

      for (std::uint32_t i = 0; i < k_ringCount; ++i) {
         m_sceneBitmap[i] = nullptr;
         m_wrappedScene[i] = nullptr;
      }
   }

   // Tear the objects down in dependency order: 11-on-12 before the D3D12 device dies.
   void releaseDeviceObjects(void)
   {
      m_swapChain = nullptr;
      m_factory = nullptr;
      m_ring.release();
      m_bridge.deinitialize();
      m_readFence = nullptr;
      m_queue = nullptr;
      m_device = nullptr;
   }

   void deinitialize(void)
   {
      if (!m_initialized)
         return;

      ctx().waitForGpu();
      m_mailbox.reset();   // a leftover fence value may never be reached by the next device's fence
      releaseWraps();
      m_bridge.flush();

      releaseDeviceObjects();
      m_initialized = false;
   }

   // Called on the UI thread while the worker is parked (no concurrent submits). The
   // GPU drain happens in the caller's ctx.resize(); here we drop the old wraps before
   // ResizeBuffers, rebuild the ring, re-wrap, and bump the generation.
   bool resize(std::uint32_t width, std::uint32_t height)
   {
      if (!m_initialized || width == 0 || height == 0)
         return false;

      releaseWraps();
      m_bridge.flush();

      winrt::check_hresult(m_swapChain->ResizeBuffers(k_swapCount, width, height, k_format, 0));
      m_ring.rebuild(m_device, width, height);
      m_width = width;
      m_height = height;

      // Re-sample the refresh: this fires on monitor moves, so the vsync-off clock tracks the
      // display the window is now on instead of the rate sampled once at init -- otherwise a
      // 60->144 Hz move would still cap presents near 60.
      m_pacer.setPeriod(presentPeriodTicks());

      wrapTargets();
      m_mailbox.reset();   // drop any old-generation frame so it is never claimed against the rebuilt ring
      ++m_generation;
      return true;
   }

   //
   // Per-frame compose + present (render worker thread)
   //

   void drawFrame(UINT backBuffer, std::uint32_t slot, IHudSource& hud)
   {
      ID2D1DeviceContext* d2d = m_bridge.d2dContext();
      d2d->SetTarget(m_targetBitmap[backBuffer].get());
      d2d->BeginDraw();
      d2d->SetTransform(D2D1::Matrix3x2F::Identity());   // scene blit is 1:1; HUD sets/restores its own transform

      const D2D1_RECT_F dest {0.0f, 0.0f, static_cast<float>(m_width), static_cast<float>(m_height)};
      if (m_sceneBitmap[slot])
         d2d->DrawBitmap(m_sceneBitmap[slot].get(), &dest, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);

      hud.drawHud(d2d, m_bridge.dwriteFactory(), static_cast<float>(m_width), static_cast<float>(m_height));
      winrt::check_hresult(d2d->EndDraw());
      d2d->SetTarget(nullptr);
   }

   // Compose ring[slot]+HUD into the back buffer + present, under the submission lock
   // (the 11on12 immediate context is not free-threaded vs the worker's submits). The
   // GPU-side Wait orders the composite after the worker's produce of this slot; the
   // read-fence Signal (after the sampling flush) frees the slot for the worker.
   void composeLocked(UINT backBuffer, const FrameTicket& ticket, IHudSource& hud)
   {
      std::lock_guard<std::mutex> lock {ctx().submissionMutex()};

      m_queue->Wait(ctx().fence(), ticket.fenceValue);
      ID3D11Resource* wrapped[] = {m_wrappedScene[ticket.slot].get(), m_wrappedBackBuffer[backBuffer].get()};
      m_bridge.acquire(wrapped, 2);
      drawFrame(backBuffer, ticket.slot, hud);
      m_bridge.release(wrapped, 2);

      m_bridge.flush();
      const std::uint64_t readDone = ++m_readFenceValue;
      winrt::check_hresult(m_queue->Signal(m_readFence.get(), readDone));
      m_ring.markRead(ticket.slot, readDone);
   }

   // Compose + present the freshest finished frame. claim() hands back each frame at most
   // once, so a no-new-frame tick simply leaves the last frame on screen. A lost device
   // is caught and flagged (never thrown) so it cannot escape the UI render handler and
   // terminate the process; the UI observes m_deviceRemoved and tears down.
   void composeAndPresent(IHudSource& hud)
   {
      if (!m_initialized || m_deviceRemoved.load())
         return;

      FrameTicket ticket;
      if (!m_mailbox.claim(ticket))
         return;
      if (ticket.generation != m_generation.load())
         return;   // a frame from before the last resize; its slot was rebuilt away

      present(ticket, hud);
   }

   // Present from the RENDER THREAD. VSYNC on -> interval 1: the driver blocks here until the
   // vertical blank, pacing the loop to the refresh. VSYNC off -> interval 0 (presentReady's
   // clock is what spaces it). Both are robust across window activation. Safe here because the
   // present is off the UI thread. The swap-chain mutex orders it against a UI SetMatrixTransform.
   void present(const FrameTicket& ticket, IHudSource& hud)
   {
      try {
         const std::lock_guard<std::mutex> lock {m_swapChainMutex};   // serialize all swap-chain access vs the UI's SetMatrixTransform
         const UINT backBuffer = m_swapChain->GetCurrentBackBufferIndex();
         composeLocked(backBuffer, ticket, hud);

         winrt::check_hresult(m_swapChain->Present(m_vsync.load() ? 1u : 0u, 0));
         m_pacer.frameShown(counterNow());   // schedules the next vsync-off present
      } catch (const winrt::hresult_error&) {
         m_deviceRemoved.store(true);
      }
   }

   // Whether to present this loop. VSYNC on: ALWAYS -- present() then blocks in Present(1) on the
   // vertical blank (the driver's own vsync). VSYNC off: present only when the pacer's schedule
   // calls for it, so the producer renders flat out between presents and exactly one frame per
   // refresh reaches the screen. Both paths are reliable across window activation.
   bool presentReady(void)
   {
      if (m_vsync.load())
         return true;

      return m_pacer.due(counterNow());
   }

   // Map the pixel-sized swap chain back to the panel's logical size (the inverse of the DPI
   // composition scale). Called on the UI thread; the mutex orders it against the worker's
   // Present so the two swap-chain calls never overlap.
   void setTransform(float scaleX, float scaleY)
   {
      const std::lock_guard<std::mutex> lock {m_swapChainMutex};
      if (!m_swapChain || scaleX <= 0.0f || scaleY <= 0.0f)
         return;

      const DXGI_MATRIX_3X2_F transform {1.0f / scaleX, 0.0f, 0.0f, 1.0f / scaleY, 0.0f, 0.0f};
      winrt::check_hresult(m_swapChain.as<IDXGISwapChain2>()->SetMatrixTransform(&transform));
   }
};


// -----------------------------------------------------------------------------
// OD2DCompositor Implementation
// -----------------------------------------------------------------------------
OD2DCompositor::OD2DCompositor() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OD2DCompositor::~OD2DCompositor() noexcept
{
   m_pImpl->deinitialize();
}
// -----------------------------------------------------------------------------
OD2DCompositor& OD2DCompositor::getInstance()
{
   static OD2DCompositor s_instance;
   return s_instance;
}
// -----------------------------------------------------------------------------
bool OD2DCompositor::initialize(std::uint32_t widthPx, std::uint32_t heightPx)
{
   return m_pImpl->initialize(widthPx, heightPx);
}
// -----------------------------------------------------------------------------
void OD2DCompositor::deinitialize(void)
{
   m_pImpl->deinitialize();
}
// -----------------------------------------------------------------------------
bool OD2DCompositor::resize(std::uint32_t widthPx, std::uint32_t heightPx)
{
   return m_pImpl->resize(widthPx, heightPx);
}
// -----------------------------------------------------------------------------
void OD2DCompositor::composeAndPresent(IHudSource& hud)
{
   m_pImpl->composeAndPresent(hud);
}
// -----------------------------------------------------------------------------
IDXGISwapChain1* OD2DCompositor::swapChain(void) const
{
   return m_pImpl->m_swapChain.get();
}
// -----------------------------------------------------------------------------
OSharedFrameRing& OD2DCompositor::ring(void)
{
   return m_pImpl->m_ring;
}
// -----------------------------------------------------------------------------
OFrameMailbox& OD2DCompositor::mailbox(void)
{
   return m_pImpl->m_mailbox;
}
// -----------------------------------------------------------------------------
ID3D12Fence* OD2DCompositor::readFence(void) const
{
   return m_pImpl->m_readFence.get();
}
// -----------------------------------------------------------------------------
std::uint64_t OD2DCompositor::generation(void) const
{
   return m_pImpl->m_generation.load();
}
// -----------------------------------------------------------------------------
void OD2DCompositor::setVsync(bool enabled)
{
   m_pImpl->m_vsync.store(enabled);
}
// -----------------------------------------------------------------------------
bool OD2DCompositor::presentReady(void)
{
   return m_pImpl->presentReady();
}
// -----------------------------------------------------------------------------
void OD2DCompositor::setTransform(float scaleX, float scaleY)
{
   m_pImpl->setTransform(scaleX, scaleY);
}
// -----------------------------------------------------------------------------
bool OD2DCompositor::deviceRemoved(void) const
{
   return m_pImpl->m_deviceRemoved.load();
}
// -----------------------------------------------------------------------------
