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

#include "framework/Graphics/Compositor/IHudSource.hpp"
#include "framework/Graphics/Compositor/OD2DCompositor.hpp"
#include "framework/Graphics/Compositor/OD3D11On12Bridge.hpp"
#include "framework/Graphics/Compositor/OFrameMailbox.hpp"
#include "framework/Graphics/Compositor/ORenderWorker.hpp"
#include "framework/Graphics/Compositor/OSharedFrameRing.hpp"
#include "framework/Graphics/Model/OModelFileReader.hpp"
#include "framework/Graphics/Renderer/O3DRenderer.hpp"
#include "support/GpuSession.hpp"
#include "support/ModelFiles.hpp"
#include "support/TemporaryDirectory.hpp"
#include "support/win32/FakeClock.hpp"

#include <d2d1_1.h>
#include <d3d11.h>
#include <dxgi1_6.h>

#include <atomic>
#include <future>
#include <mutex>
#include <set>
#include <thread>

using namespace anka::Graphics::Compositor;
using namespace ayzit::Tests;
using namespace std::chrono_literals;
using anka::Graphics::D3D12::OD3D12Context;
using anka::Graphics::Renderer::O3DRenderer;
using anka::Graphics::Renderer::RenderView;

// ---------------------------------------------------------------------------------------
// Mailbox
// ---------------------------------------------------------------------------------------

TEST(FrameMailboxTest, DeliversEachFrameOnce)
{
   OFrameMailbox mailbox;
   FrameTicket   ticket;
   EXPECT_FALSE(mailbox.claim(ticket));
   EXPECT_FALSE(mailbox.publish({1, 10, 640, 480, 3}).has_value());

   ASSERT_TRUE(mailbox.claim(ticket));
   EXPECT_EQ(1u, ticket.slot);
   EXPECT_EQ(10u, ticket.fenceValue);
   EXPECT_EQ(480u, ticket.height);
   EXPECT_EQ(3u, ticket.generation);
   EXPECT_FALSE(mailbox.claim(ticket));
}

// Latest wins, and the producer learns which slot it may use again.
TEST(FrameMailboxTest, ANewerFrameReplacesAnUnclaimedOne)
{
   OFrameMailbox mailbox;
   mailbox.publish({.slot = 0});
   EXPECT_EQ(std::optional<std::uint32_t> {0}, mailbox.publish({.slot = 1}));
   EXPECT_EQ(std::optional<std::uint32_t> {1}, mailbox.publish({.slot = 2}));
   FrameTicket ticket;
   mailbox.claim(ticket);
   EXPECT_EQ(2u, ticket.slot);
   EXPECT_FALSE(mailbox.publish({.slot = 0}).has_value());   // a claimed frame was not dropped
}

TEST(FrameMailboxTest, ResetForgetsTheFrame)
{
   OFrameMailbox mailbox;
   FrameTicket   ticket;
   mailbox.publish({.slot = 1});
   mailbox.reset();

   EXPECT_FALSE(mailbox.claim(ticket));
   EXPECT_FALSE(mailbox.publish({.slot = 2}).has_value());
}

namespace
{
   using Slots = std::vector<std::uint32_t>;

   // Claims frames until the producer is done and the mailbox is empty.
   Slots claimAll(OFrameMailbox& mailbox, const std::atomic<bool>& done)
   {
      Slots       claimed;
      FrameTicket ticket;
      for (bool last {false}; !last;) {
         last = done;   // read before the claims, so nothing published earlier is missed
         while (mailbox.claim(ticket))
            claimed.push_back(ticket.slot);
      }
      return claimed;
   }

   // Publishes 'frames' frames and returns how many replaced an unclaimed one.
   std::size_t publishAll(OFrameMailbox& mailbox, std::uint32_t frames)
   {
      std::size_t dropped {0};
      for (std::uint32_t i {0}; i < frames; ++i)
         dropped += mailbox.publish({.slot = i}).has_value() ? 1 : 0;

      return dropped;
   }
}

// Every published frame is either claimed or reported as dropped, never both, never lost.
TEST(FrameMailboxTest, NoFrameIsLostBetweenTwoThreads)
{
   constexpr std::uint32_t k_frames {20'000};
   OFrameMailbox           mailbox;
   std::atomic<bool>       done {false};
   auto                    consumer = std::async(std::launch::async, [&] { return claimAll(mailbox, done); });
   const std::size_t       dropped {publishAll(mailbox, k_frames)};
   done = true;
   const Slots claimed {consumer.get()};

   EXPECT_TRUE(std::is_sorted(claimed.begin(), claimed.end()));
   EXPECT_EQ(k_frames, claimed.size() + dropped);
}

// ---------------------------------------------------------------------------------------
// Shared frame ring
// ---------------------------------------------------------------------------------------

namespace
{
   class DeviceTest : public testing::Test
   {
      protected:
         void SetUp() override { ASSERT_TRUE(m_context.initialize(64, 32)); }

         void TearDown() override
         {
            EXPECT_EQ("", validationErrors(m_context.device()));
            m_context.deinitialize();
         }

         winrt::com_ptr<ID3D12Fence> fence(void) const
         {
            winrt::com_ptr<ID3D12Fence> result;
            winrt::check_hresult(m_context.device()->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(result.put())));
            return result;
         }

         OD3D12Context& m_context {OD3D12Context::getInstance()};
   };

   class SharedFrameRingTest : public DeviceTest
   {
      protected:
         void SetUp() override
         {
            DeviceTest::SetUp();
            ASSERT_TRUE(m_ring.rebuild(m_context.device(), 16, 8));
            m_produce = fence();
            m_read    = fence();
         }

         std::optional<std::uint32_t> acquire(void) { return m_ring.acquireWriteSlot(m_produce.get(), m_read.get()); }

         OSharedFrameRing            m_ring;
         winrt::com_ptr<ID3D12Fence> m_produce;
         winrt::com_ptr<ID3D12Fence> m_read;
         using Slot = std::optional<std::uint32_t>;
   };
}

TEST_F(SharedFrameRingTest, HasThreeTargets)
{
   EXPECT_EQ(3u, m_ring.count());
   std::set<SIZE_T> handles;
   for (std::uint32_t slot {0}; slot < 3; ++slot) {
      ASSERT_NE(nullptr, m_ring.resource(slot));
      EXPECT_EQ(16u, m_ring.resource(slot)->GetDesc().Width);
      handles.insert(m_ring.rtv(slot).ptr);
   }
   EXPECT_EQ(3u, handles.size());
   EXPECT_EQ(nullptr, m_ring.resource(3));
}

TEST_F(SharedFrameRingTest, RefusesImpossibleSizes)
{
   EXPECT_FALSE(m_ring.rebuild(nullptr, 8, 8));
   EXPECT_FALSE(m_ring.rebuild(m_context.device(), 0, 8));
   EXPECT_FALSE(m_ring.rebuild(m_context.device(), 8, 0));
   EXPECT_EQ(16u, m_ring.resource(0)->GetDesc().Width);
}

TEST_F(SharedFrameRingTest, HandsOutSlotsInTurn)
{
   EXPECT_EQ(Slot {0}, acquire());
   EXPECT_EQ(Slot {1}, acquire());
   EXPECT_EQ(Slot {2}, acquire());
   EXPECT_EQ(Slot {0}, acquire());
   EXPECT_EQ(std::nullopt, m_ring.acquireWriteSlot(nullptr, m_read.get()));
   EXPECT_EQ(std::nullopt, m_ring.acquireWriteSlot(m_produce.get(), nullptr));
}

// A published slot stays reserved until the reader is done AND the GPU has passed both fences.
TEST_F(SharedFrameRingTest, ASlotReturnsOnlyWhenEveryoneIsDone)
{
   for (std::uint32_t slot {0}; slot < 3; ++slot)
      m_ring.markPublished(slot, 5);
   EXPECT_EQ(std::nullopt, acquire());
   m_ring.markRead(1, 9);
   EXPECT_EQ(std::nullopt, acquire());
   m_produce->Signal(5);
   EXPECT_EQ(std::nullopt, acquire());
   m_read->Signal(9);
   EXPECT_EQ(Slot {1}, acquire());
}

TEST_F(SharedFrameRingTest, ADroppedFrameWaitsOnlyForItsOwnFence)
{
   for (std::uint32_t slot {0}; slot < 3; ++slot)
      m_ring.markPublished(slot, 5);
   m_ring.markSuperseded(2);
   EXPECT_EQ(std::nullopt, acquire());
   m_produce->Signal(5);

   EXPECT_EQ(Slot {2}, acquire());
}

TEST_F(SharedFrameRingTest, UnknownSlotsAreIgnored)
{
   m_ring.markPublished(3, 100);
   m_ring.markSuperseded(99);
   m_ring.markRead(3, 100);

   EXPECT_EQ(Slot {0}, acquire());
}

TEST_F(SharedFrameRingTest, RebuildingFreesEverySlot)
{
   for (std::uint32_t slot {0}; slot < 3; ++slot)
      m_ring.markPublished(slot, 1'000);
   ASSERT_TRUE(m_ring.rebuild(m_context.device(), 32, 32));
   EXPECT_EQ(Slot {0}, acquire());
   EXPECT_EQ(32u, m_ring.resource(2)->GetDesc().Width);
   m_ring.release();
   EXPECT_EQ(nullptr, m_ring.resource(0));
}

// ---------------------------------------------------------------------------------------
// Direct2D on Direct3D 12
// ---------------------------------------------------------------------------------------

namespace
{
   HRESULT clearGreen(ID2D1DeviceContext* context, ID2D1Bitmap1* target)
   {
      context->SetTarget(target);
      context->BeginDraw();
      context->Clear(D2D1_COLOR_F {0.0f, 1.0f, 0.0f, 1.0f});

      return context->EndDraw();
   }

   void finishPaint(OD3D11On12Bridge& bridge, ID3D11Resource* const (&resources)[1])
   {
      bridge.d2dContext()->SetTarget(nullptr);
      bridge.release(resources, 1);
      bridge.flush();
   }

   // Paints a ring slot green through Direct2D, the way the compositor draws a frame.
   HRESULT paintGreen(OD3D11On12Bridge& bridge, ID3D12Resource* target)
   {
      const auto wrapped = bridge.wrap(target, D3D11_BIND_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET);
      const auto bitmap = bridge.bitmapFor(wrapped.get(), DXGI_FORMAT_R8G8B8A8_UNORM, true);
      ID3D11Resource* const resources[1] {wrapped.get()};
      bridge.acquire(resources, 1);
      const HRESULT result {clearGreen(bridge.d2dContext(), bitmap.get())};
      finishPaint(bridge, resources);

      return result;
   }
}

TEST_F(DeviceTest, TheBridgeStartsOnceAndStops)
{
   OD3D11On12Bridge bridge;
   EXPECT_FALSE(bridge.isInitialized());
   EXPECT_TRUE(bridge.initialize(m_context.device(), m_context.queue()));
   EXPECT_TRUE(bridge.initialize(m_context.device(), m_context.queue()));
   EXPECT_NE(nullptr, bridge.dwriteFactory());
   bridge.deinitialize();

   EXPECT_FALSE(bridge.isInitialized());
}

TEST_F(DeviceTest, TheBridgeDrawsDirect2DIntoADirect3D12Texture)
{
   OSharedFrameRing ring;
   ring.rebuild(m_context.device(), 16, 8);
   OD3D11On12Bridge bridge;
   ASSERT_TRUE(bridge.initialize(m_context.device(), m_context.queue()));

   EXPECT_HRESULT_SUCCEEDED(paintGreen(bridge, ring.resource(0)));
   EXPECT_EQ(k_greenPixel, readBack(m_context, ring.resource(0), D3D12_RESOURCE_STATE_RENDER_TARGET).at(15, 7));
   bridge.deinitialize();
}

// ---------------------------------------------------------------------------------------
// Compositor
// ---------------------------------------------------------------------------------------

namespace
{
   // Counts the frames that reach the screen and remembers their size.
   class CountingHud final : public IHudSource
   {
      public:
         void drawHud(ID2D1DeviceContext*, IDWriteFactory*, float widthPx, float heightPx) override
         {
            width  = widthPx;
            height = heightPx;
            ++frames;
         }

         std::atomic<int>   frames {0};
         std::atomic<float> width {0.0f};
         std::atomic<float> height {0.0f};
   };

   class CompositorTest : public DeviceTest
   {
      protected:
         void SetUp() override
         {
            DeviceTest::SetUp();
            ASSERT_TRUE(m_compositor.initialize(64, 32));
         }

         void TearDown() override
         {
            m_compositor.setVsync(false);
            m_compositor.deinitialize();
            DeviceTest::TearDown();
         }

         // Submits an empty frame for the next free slot, as the render worker would.
         void publishFrame(void)
         {
            const auto slot = m_compositor.ring().acquireWriteSlot(m_context.fence(), m_compositor.readFence());
            ASSERT_TRUE(slot.has_value());
            m_context.beginFrameForSlot(*slot);
            const std::uint64_t value {m_context.closeExecuteAndSignalProduce()};
            m_compositor.ring().markPublished(*slot, value);
            m_compositor.mailbox().publish({*slot, value, 64, 32, m_compositor.generation()});
         }

         OD2DCompositor& m_compositor {OD2DCompositor::getInstance()};
         CountingHud     m_hud;
   };
}

TEST_F(CompositorTest, StartsOnceAndStopsCleanly)
{
   IDXGISwapChain1* chain {m_compositor.swapChain()};
   EXPECT_NE(nullptr, chain);
   EXPECT_TRUE(m_compositor.initialize(999, 999));
   EXPECT_EQ(chain, m_compositor.swapChain());
   m_compositor.deinitialize();
   m_compositor.deinitialize();
   EXPECT_EQ(nullptr, m_compositor.swapChain());
   EXPECT_FALSE(m_compositor.resize(10, 10));
   m_compositor.composeAndPresent(m_hud);
   EXPECT_EQ(0, m_hud.frames);
}

TEST_F(CompositorTest, PresentsAFrameExactlyOnce)
{
   m_compositor.composeAndPresent(m_hud);
   EXPECT_EQ(0, m_hud.frames);   // nothing published yet
   publishFrame();
   m_compositor.composeAndPresent(m_hud);
   m_compositor.composeAndPresent(m_hud);

   EXPECT_EQ(1, m_hud.frames);
   EXPECT_EQ(64.0f, m_hud.width.load());
   EXPECT_EQ(32.0f, m_hud.height.load());
   EXPECT_FALSE(m_compositor.deviceRemoved());
}

TEST_F(CompositorTest, ManyFramesReuseTheRing)
{
   for (int i {0}; i < 12; ++i) {
      m_context.waitForGpu();
      publishFrame();
      m_compositor.composeAndPresent(m_hud);
   }

   EXPECT_EQ(12, m_hud.frames);
}

TEST_F(CompositorTest, ResizingDropsOldFrames)
{
   const std::uint64_t generation {m_compositor.generation()};
   publishFrame();
   m_context.waitForGpu();
   ASSERT_TRUE(m_compositor.resize(100, 50));
   EXPECT_GT(m_compositor.generation(), generation);
   m_compositor.composeAndPresent(m_hud);
   EXPECT_EQ(0, m_hud.frames);
}

TEST_F(CompositorTest, ResizingChangesThePicture)
{
   EXPECT_FALSE(m_compositor.resize(0, 5));
   ASSERT_TRUE(m_compositor.resize(100, 50));
   publishFrame();
   m_compositor.composeAndPresent(m_hud);

   EXPECT_EQ(100.0f, m_hud.width.load());
}

TEST_F(CompositorTest, FramesOfAnotherGenerationAreSkipped)
{
   m_compositor.mailbox().publish({0, 0, 64, 32, m_compositor.generation() + 1});
   m_compositor.composeAndPresent(m_hud);

   EXPECT_EQ(0, m_hud.frames);
}

// A frame left over from the old device carries a fence value the new device's fence may not
// reach, and the queue would wait for it.
TEST_F(CompositorTest, ARestartForgetsPendingFrames)
{
   publishFrame();
   m_compositor.deinitialize();
   ASSERT_TRUE(m_compositor.initialize(64, 32));
   FrameTicket ticket;

   EXPECT_FALSE(m_compositor.mailbox().claim(ticket));
}

TEST_F(CompositorTest, PresentsAgainAfterARestart)
{
   publishFrame();
   m_compositor.deinitialize();
   ASSERT_TRUE(m_compositor.initialize(64, 32));
   publishFrame();
   m_compositor.composeAndPresent(m_hud);

   EXPECT_EQ(1, m_hud.frames);
}

// Direct3D 11 on 12 expects every resource in the state its wrap declares. Several frames,
// so that each back buffer and each ring slot is used more than once.
TEST_F(CompositorTest, ComposingRespectsResourceStates)
{
   for (int i {0}; i < 7; ++i) {
      publishFrame();
      m_compositor.composeAndPresent(m_hud);
      m_context.waitForGpu();
   }

   EXPECT_EQ("", validationErrors(m_context.device()));
}

TEST_F(CompositorTest, PacesPresentationToTheDisplay)
{
   publishFrame();
   m_compositor.composeAndPresent(m_hud);
   EXPECT_FALSE(m_compositor.presentReady());   // a refresh has not passed yet
   m_compositor.setVsync(true);
   EXPECT_TRUE(m_compositor.presentReady());    // the present call itself waits instead
   m_compositor.setVsync(false);
   std::this_thread::sleep_for(120ms);
   EXPECT_TRUE(m_compositor.presentReady());
}

TEST_F(CompositorTest, TheTransformUndoesTheDisplayScale)
{
   DXGI_MATRIX_3X2_F matrix {};
   winrt::com_ptr<IDXGISwapChain2> chain;
   winrt::check_hresult(m_compositor.swapChain()->QueryInterface(IID_PPV_ARGS(chain.put())));
   m_compositor.setTransform(1.5f, 2.0f);
   m_compositor.setTransform(0.0f, 1.0f);
   m_compositor.setTransform(1.0f, -1.0f);
   chain->GetMatrixTransform(&matrix);

   EXPECT_FLOAT_EQ(1.0f / 1.5f, matrix._11);
   EXPECT_FLOAT_EQ(0.5f, matrix._22);
}

// ---------------------------------------------------------------------------------------
// Render worker
// ---------------------------------------------------------------------------------------

namespace
{
   template <typename Condition>
   bool eventually(Condition condition, std::chrono::seconds limit = 20s)
   {
      const auto end = std::chrono::steady_clock::now() + limit;
      while (std::chrono::steady_clock::now() < end) {
         if (condition())
            return true;
         std::this_thread::sleep_for(2ms);
      }
      return false;
   }

   // Remembers what the scene looked like in every presented frame, as a hash of its pixels.
   class SceneRecordingHud final : public IHudSource
   {
      public:
         void drawHud(ID2D1DeviceContext* d2d, IDWriteFactory*, float widthPx, float heightPx) override
         {
            const std::size_t image {hashOfTarget(*d2d, static_cast<UINT32>(widthPx), static_cast<UINT32>(heightPx))};
            const std::lock_guard<std::mutex> lock {m_mutex};
            m_images.push_back(image);
         }

         void clear(void)
         {
            const std::lock_guard<std::mutex> lock {m_mutex};
            m_images.clear();
         }

         std::vector<std::size_t> images(void) const
         {
            const std::lock_guard<std::mutex> lock {m_mutex};
            return m_images;
         }

      private:
         static std::size_t hashOfTarget(ID2D1DeviceContext& d2d, UINT32 width, UINT32 height)
         {
            const auto       copy = readableCopy(d2d, width, height);
            D2D1_MAPPED_RECT pixels {};
            winrt::check_hresult(copy->Map(D2D1_MAP_OPTIONS_READ, &pixels));

            std::string bytes;
            for (UINT32 row {0}; row < height; ++row)
               bytes.append(reinterpret_cast<const char*>(pixels.bits) + row * pixels.pitch, width * 4);
            copy->Unmap();
            return std::hash<std::string> {}(bytes);
         }

         // The picture drawn so far, in memory the CPU may read.
         static winrt::com_ptr<ID2D1Bitmap1> readableCopy(ID2D1DeviceContext& d2d, UINT32 width, UINT32 height)
         {
            winrt::com_ptr<ID2D1Image> target;
            d2d.GetTarget(target.put());
            const auto source = target.as<ID2D1Bitmap1>();
            const D2D1_BITMAP_PROPERTIES1 properties {source->GetPixelFormat(), 96.0f, 96.0f, D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, nullptr};

            winrt::com_ptr<ID2D1Bitmap1> copy;
            winrt::check_hresult(d2d.Flush());
            winrt::check_hresult(d2d.CreateBitmap({width, height}, nullptr, 0, properties, copy.put()));
            winrt::check_hresult(copy->CopyFromBitmap(nullptr, source.get(), nullptr));
            return copy;
         }

         mutable std::mutex       m_mutex;
         std::vector<std::size_t> m_images;
   };

   // The real worker thread between the real renderer and the real compositor.
   class RenderWorkerTest : public testing::Test
   {
      protected:
         void SetUp() override
         {
            FakeClock::reset();
            ASSERT_TRUE(m_renderer.resize(64, 32));
            ASSERT_TRUE(m_compositor.initialize(64, 32));
            m_worker = std::make_unique<ORenderWorker>(m_renderer, m_context, m_compositor, m_hud);
            RenderView view;
            XMStoreFloat4x4(&view.viewProj, DirectX::XMMatrixPerspectiveFovLH(0.8f, 2.0f, 0.1f, 100.0f));
            view.viewportWidth  = 64;
            view.viewportHeight = 32;
            m_worker->submitView(view);
         }

         void TearDown() override
         {
            m_worker.reset();
            EXPECT_EQ("", validationErrors(m_context.device()));
            m_compositor.deinitialize();
            m_renderer.deinitialize();
         }

         static std::shared_ptr<const anka::Graphics::Model::Model> model(void)
         {
            const TemporaryDirectory directory;
            const auto path = directory.write(L"a.gltf", ModelFiles::animatedGltf());
            return std::make_shared<const anka::Graphics::Model::Model>(anka::Graphics::Model::OModelFileReader::getInstance().read(path));
         }

         O3DRenderer&                   m_renderer {O3DRenderer::getInstance()};
         OD3D12Context&                 m_context {OD3D12Context::getInstance()};
         OD2DCompositor&                m_compositor {OD2DCompositor::getInstance()};
         CountingHud                    m_hud;
         std::unique_ptr<ORenderWorker> m_worker;
   };
}

TEST_F(RenderWorkerTest, WaitsForTheWindowToBecomeActive)
{
   m_worker->start();
   m_worker->start();   // a second start is ignored
   std::this_thread::sleep_for(50ms);
   EXPECT_EQ(0, m_hud.frames);
   m_worker->setWindowActive(true);

   EXPECT_TRUE(eventually([this] { return m_hud.frames > 5; }));
}

TEST_F(RenderWorkerTest, StopsDrawingInAnInactiveWindow)
{
   m_worker->start();
   m_worker->setWindowActive(true);
   ASSERT_TRUE(eventually([this] { return m_hud.frames > 2; }));
   m_worker->setWindowActive(false);
   m_worker->beginReconfigure();   // returns once the worker is parked
   const int frames {m_hud.frames};
   std::this_thread::sleep_for(50ms);
   EXPECT_EQ(frames, m_hud.frames);
   m_worker->endReconfigure();
}

// Opening a file by double click may leave the window inactive; the model must still show up.
TEST_F(RenderWorkerTest, ANewModelIsShownEvenInAnInactiveWindow)
{
   m_worker->start();
   EXPECT_FALSE(m_worker->modelPending());
   m_worker->submitModel(model());
   m_worker->submitAnimation({0, 0.5});

   EXPECT_TRUE(eventually([this] { return !m_worker->modelPending(); }));
   EXPECT_GT(m_hud.frames, 0);
   m_worker->submitModel(nullptr);   // closing the model is a change as well
   EXPECT_TRUE(m_worker->modelPending() || m_hud.frames > 0);
   EXPECT_TRUE(eventually([this] { return !m_worker->modelPending(); }));
}

namespace
{
   using anka::Graphics::Animation::PlaybackCue;

   // The sample model in front of a camera, drawn by a worker whose every frame is recorded.
   class PlaybackRenderTest : public RenderWorkerTest
   {
      protected:
         void SetUp() override
         {
            RenderWorkerTest::SetUp();
            m_worker = std::make_unique<ORenderWorker>(m_renderer, m_context, m_compositor, m_recorder);
            m_worker->submitView(viewOfTheModel());
            m_worker->submitModel(model());
            m_worker->start();
            m_worker->setWindowActive(true);
            ASSERT_TRUE(eventually([this] { return !m_worker->modelPending(); }));
         }

         void TearDown() override
         {
            m_worker.reset();   // before the recorder it draws into
            RenderWorkerTest::TearDown();
         }

         static RenderView viewOfTheModel(void)
         {
            const auto camera = DirectX::XMMatrixLookAtLH({2.0f, 0.5f, -6.0f, 1.0f}, {2.0f, 0.5f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f, 0.0f});
            RenderView view;
            XMStoreFloat4x4(&view.viewProj, camera * DirectX::XMMatrixPerspectiveFovLH(0.8f, 2.0f, 0.1f, 100.0f));
            view.cameraPos      = {2.0f, 0.5f, -6.0f, 1.0f};
            view.viewportWidth  = 64;
            view.viewportHeight = 32;
            return view;
         }

         // Submits one single cue, then stays silent and counts the different pictures of half a second.
         std::size_t distinctImages(const PlaybackCue& cue)
         {
            m_worker->submitAnimation(cue);
            std::this_thread::sleep_for(200ms);   // frames of the previous cue are through
            m_recorder.clear();
            std::this_thread::sleep_for(500ms);
            const std::vector<std::size_t> images {m_recorder.images()};
            return std::set<std::size_t> {images.begin(), images.end()}.size();
         }

         SceneRecordingHud m_recorder;
   };
}

TEST_F(PlaybackRenderTest, AHeldCueKeepsTheModelPerfectlyStill)
{
   EXPECT_EQ(1u, distinctImages({0, 0.3, 0.0, PlaybackCue::Clock::now()}));
}

// The heart of smooth playback: the model moves from frame to frame without another word from
// the UI thread. About 30 pictures on an idle machine; a loaded one draws fewer.
TEST_F(PlaybackRenderTest, TheModelKeepsMovingWithoutFurtherUpdates)
{
   EXPECT_GT(distinctImages({0, 0.0, 1.0, PlaybackCue::Clock::now()}), 5u);
}

TEST_F(RenderWorkerTest, ReconfiguringPausesTheWorker)
{
   m_worker->start();
   m_worker->setWindowActive(true);
   ASSERT_TRUE(eventually([this] { return m_hud.frames > 2; }));
   m_worker->beginReconfigure();
   const int frames {m_hud.frames};
   EXPECT_TRUE(m_renderer.resize(96, 48));
   EXPECT_TRUE(m_compositor.resize(96, 48));
   EXPECT_EQ(frames, m_hud.frames);
   m_worker->endReconfigure();

   EXPECT_TRUE(eventually([this] { return m_hud.width == 96.0f; }));
}

TEST_F(RenderWorkerTest, StoppingIsSafeAtAnyTime)
{
   m_worker->stop();               // before the start
   m_worker->beginReconfigure();   // must not wait for a thread that does not exist
   m_worker->endReconfigure();
   m_worker->start();
   m_worker->setWindowActive(true);
   m_worker->stop();
   m_worker->stop();
   m_worker->start();              // and again from the beginning

   EXPECT_TRUE(eventually([this] { return m_hud.frames > 0; }));
}

// The rate runs on the fake clock, which is moved only while the worker is parked.
TEST_F(RenderWorkerTest, MeasuresItsFrameRate)
{
   EXPECT_EQ(0.0, m_worker->renderFps());
   m_worker->start();
   m_worker->setWindowActive(true);
   ASSERT_TRUE(eventually([this] { return m_hud.frames > 2; }));
   m_worker->beginReconfigure();
   FakeClock::instance().advance(2.0);
   m_worker->endReconfigure();

   EXPECT_TRUE(eventually([this] { return m_worker->renderFps() > 0.0; }));
}
