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

#include "framework/GUI/Presentation/OImagePresenter.hpp"
#include "framework/Graphics/Bitmap/OBitmapFactory.hpp"
#include "framework/Graphics/Bitmap/OContinuousBitmap.hpp"
#include "framework/Graphics/Bitmap/OStillBitmap.hpp"
#include "framework/Graphics/Bitmap/OSurfaceBitmapFactory.hpp"
#include "framework/Graphics/Renderer/O2DRenderer.hpp"
#include "framework/Graphics/Resource/OGraphicsResourceKeeper.hpp"
#include "support/ObjectContract.hpp"
#include "support/Pixels.hpp"

#include <wincodec.h>

using namespace anka::Graphics;
using namespace anka::Graphics::Bitmap;
using namespace ayzit::Tests;
using namespace std::chrono_literals;
using anka::GUI::Presentation::OImagePresenter;
using Image::ImageSequence;
using Renderer::O2DRenderer;
using Resource::OGraphicsResourceKeeper;
using winrt::Microsoft::UI::Xaml::DispatcherTimer;

namespace
{
   constexpr D2D1_COLOR_F k_red {1.0f, 0.0f, 0.0f, 1.0f};
   constexpr D2D1_COLOR_F k_transparent {0.0f, 0.0f, 0.0f, 0.0f};

   // Direct2D in software on an 8 x 4 surface.
   class SurfaceTest : public testing::Test
   {
      protected:
         void SetUp() override
         {
            ASSERT_TRUE(m_renderer.initialize());
            m_surface = m_keeper.createSurface({8, 4});
            ASSERT_NE(k_invalidSurface, m_surface);
         }

         void TearDown() override { m_renderer.deinitialize(); }

         std::vector<Pixel> pixels(void) const
         {
            const D2D1_SIZE_U  size {m_keeper.surfaceSize(m_surface)};
            std::vector<Pixel> result(std::size_t {size.width} * size.height);
            EXPECT_TRUE(m_renderer.copyPixels(m_surface, reinterpret_cast<std::uint8_t*>(result.data()), size.width * 4, static_cast<std::uint32_t>(result.size() * 4)));
            return result;
         }

         Pixel at(int x, int y) const { return pixels()[static_cast<std::size_t>(y) * m_keeper.surfaceSize(m_surface).width + x]; }

         winrt::com_ptr<ID2D1Bitmap> upload(Pixel color) const
         {
            const Image::DecodedImage   image {solidImage(8, 4, color)};
            winrt::com_ptr<ID2D1Bitmap> bitmap;
            EXPECT_TRUE(OBitmapFactory::getInstance().createFromMemory(m_surface, image.pixels(), image.stride(), {8, 4}, bitmap.put()));
            return bitmap;
         }

         O2DRenderer&             m_renderer {O2DRenderer::getInstance()};
         OGraphicsResourceKeeper& m_keeper {OGraphicsResourceKeeper::getInstance()};
         SurfaceId                m_surface {k_invalidSurface};
   };
}

// ---------------------------------------------------------------------------------------
// Resource keeper
// ---------------------------------------------------------------------------------------

TEST_F(SurfaceTest, SingletonsHonourTheObjectContract)
{
   expectObjectContract(m_keeper);
   expectObjectContract(m_renderer);
   expectObjectContract(OBitmapFactory::getInstance());
   expectObjectContract(OSurfaceBitmapFactory::getInstance());
}

TEST_F(SurfaceTest, ASurfaceHasEverythingBehindItsId)
{
   EXPECT_NE(nullptr, m_keeper.renderTarget(m_surface));
   EXPECT_NE(nullptr, m_keeper.wicBitmap(m_surface));
   EXPECT_NE(nullptr, m_keeper.dwriteFactory());
   EXPECT_EQ(8u, m_keeper.surfaceSize(m_surface).width);
}

TEST_F(SurfaceTest, SurfacesNeedAnArea)
{
   EXPECT_EQ(k_invalidSurface, m_keeper.createSurface({0, 4}));
   EXPECT_EQ(k_invalidSurface, m_keeper.createSurface({4, 0}));
   EXPECT_FALSE(m_keeper.resizeSurface(m_surface, {0, 0}));
   EXPECT_EQ(8u, m_keeper.surfaceSize(m_surface).width);
}

TEST_F(SurfaceTest, UnknownIdsAreHarmless)
{
   for (const SurfaceId id : {k_invalidSurface, SurfaceId {999'999}}) {
      EXPECT_EQ(nullptr, m_keeper.renderTarget(id));
      EXPECT_EQ(nullptr, m_keeper.wicBitmap(id));
      EXPECT_EQ(0u, m_keeper.surfaceSize(id).width);
      EXPECT_FALSE(m_keeper.resizeSurface(id, {2, 2}));
      EXPECT_FALSE(m_keeper.destroySurface(id));
      EXPECT_FALSE(m_renderer.beginDraw(id));
   }
}

TEST_F(SurfaceTest, IdsAreNeverReused)
{
   const SurfaceId second {m_keeper.createSurface({1, 1})};
   EXPECT_TRUE(m_keeper.destroySurface(second));
   EXPECT_FALSE(m_keeper.destroySurface(second));
   EXPECT_NE(second, m_keeper.createSurface({1, 1}));
}

TEST_F(SurfaceTest, ResizingKeepsTheId)
{
   EXPECT_TRUE(m_keeper.resizeSurface(m_surface, {20, 10}));
   EXPECT_EQ(20u, m_keeper.surfaceSize(m_surface).width);
   EXPECT_EQ(200u, pixels().size());
}

TEST_F(SurfaceTest, InitializingTwiceKeepsTheSurfaces)
{
   EXPECT_TRUE(m_keeper.initialize());
   EXPECT_NE(nullptr, m_keeper.renderTarget(m_surface));
}

TEST_F(SurfaceTest, AfterDeinitializingNothingWorksUntilTheNextStart)
{
   m_keeper.deinitialize();
   EXPECT_EQ(nullptr, m_keeper.renderTarget(m_surface));
   EXPECT_EQ(nullptr, m_keeper.dwriteFactory());
   EXPECT_EQ(k_invalidSurface, m_keeper.createSurface({4, 4}));
   EXPECT_TRUE(m_keeper.initialize());
   EXPECT_NE(k_invalidSurface, m_keeper.createSurface({4, 4}));
}

// ---------------------------------------------------------------------------------------
// 2D renderer
// ---------------------------------------------------------------------------------------

TEST_F(SurfaceTest, ClearsToAColor)
{
   ASSERT_TRUE(m_renderer.beginDraw(m_surface));
   EXPECT_TRUE(m_renderer.clear(k_red));
   EXPECT_TRUE(m_renderer.endDraw());

   for (const Pixel pixel : pixels())
      EXPECT_EQ(k_redPixel, pixel);
}

TEST_F(SurfaceTest, DrawingNeedsAnOpenFrame)
{
   const auto bitmap = upload(k_redPixel);

   EXPECT_FALSE(m_renderer.clear(k_red));
   EXPECT_FALSE(m_renderer.setTransform(D2D1::Matrix3x2F::Identity()));
   EXPECT_FALSE(m_renderer.drawBitmap({0, 0, 8, 4}, {0, 0, 8, 4}, bitmap.get()));
   EXPECT_FALSE(m_renderer.drawText(L"x", 0, 0, 10, k_red));
   EXPECT_FALSE(m_renderer.endDraw());
}

TEST_F(SurfaceTest, DrawsPartOfABitmapToItsPlace)
{
   const auto bitmap = upload(k_bluePixel);
   m_renderer.beginDraw(m_surface);
   m_renderer.clear(k_red);
   EXPECT_FALSE(m_renderer.drawBitmap({0, 0, 1, 1}, {0, 0, 1, 1}, nullptr));
   EXPECT_TRUE(m_renderer.drawBitmap({0, 0, 2, 2}, {4, 0, 8, 4}, bitmap.get()));
   m_renderer.endDraw();

   EXPECT_EQ(k_redPixel, at(3, 2));
   EXPECT_EQ(k_bluePixel, at(4, 2));
}

TEST_F(SurfaceTest, TheTransformLastsOneFrame)
{
   const auto bitmap = upload(k_bluePixel);
   for (const Pixel expected : {k_clearPixel, k_bluePixel}) {
      m_renderer.beginDraw(m_surface);
      m_renderer.clear(k_transparent);
      if (expected == k_clearPixel)
         EXPECT_TRUE(m_renderer.setTransform(D2D1::Matrix3x2F::Translation(4.0f, 0.0f)));
      m_renderer.drawBitmap({0, 0, 8, 4}, {0, 0, 8, 4}, bitmap.get());
      m_renderer.endDraw();
      EXPECT_EQ(expected, at(0, 0));
   }
}

TEST_F(SurfaceTest, TextLeavesInk)
{
   m_keeper.resizeSurface(m_surface, {64, 32});
   m_renderer.beginDraw(m_surface);
   m_renderer.clear(k_transparent);
   EXPECT_TRUE(m_renderer.drawText(L"\u015E", 0, 0, 20, k_red));
   EXPECT_TRUE(m_renderer.drawText(L"", 0, 0, 20, k_red));
   EXPECT_FALSE(m_renderer.drawText(L"x", 0, 0, 0, k_red));   // no such font size
   m_renderer.endDraw();

   const std::vector<Pixel> all {pixels()};
   EXPECT_TRUE(std::any_of(all.begin(), all.end(), [](const Pixel& pixel) { return pixel.alpha > 128; }));
}

TEST_F(SurfaceTest, CopyingChecksItsTarget)
{
   std::uint8_t tooSmall[16] {};

   EXPECT_FALSE(m_renderer.copyPixels(m_surface, nullptr, 32, 128));
   EXPECT_FALSE(m_renderer.copyPixels(k_invalidSurface, tooSmall, 32, 16));
   EXPECT_FALSE(m_renderer.copyPixels(m_surface, tooSmall, 32, sizeof(tooSmall)));
}

// ---------------------------------------------------------------------------------------
// Bitmap factories
// ---------------------------------------------------------------------------------------

TEST_F(SurfaceTest, BitmapsComeFromMemoryOrWic)
{
   winrt::com_ptr<ID2D1Bitmap> bitmap;
   EXPECT_TRUE(OBitmapFactory::getInstance().createFromWicSource(m_surface, m_keeper.wicBitmap(m_surface), bitmap.put()));
   EXPECT_EQ(8u, bitmap->GetPixelSize().width);
   EXPECT_EQ(4u, upload(k_redPixel)->GetPixelSize().height);
}

TEST_F(SurfaceTest, BitmapFactoryRejectsMissingArguments)
{
   OBitmapFactory&             factory {OBitmapFactory::getInstance()};
   const std::uint32_t         pixel {0};
   winrt::com_ptr<ID2D1Bitmap> bitmap;

   EXPECT_FALSE(factory.createFromMemory(m_surface, nullptr, 4, {1, 1}, bitmap.put()));
   EXPECT_FALSE(factory.createFromMemory(m_surface, &pixel, 4, {1, 1}, nullptr));
   EXPECT_FALSE(factory.createFromMemory(k_invalidSurface, &pixel, 4, {1, 1}, bitmap.put()));
   EXPECT_FALSE(factory.createFromWicSource(m_surface, nullptr, bitmap.put()));
   EXPECT_FALSE(factory.createFromWicSource(k_invalidSurface, m_keeper.wicBitmap(m_surface), bitmap.put()));
}

TEST_F(SurfaceTest, OneFrameMakesAStillBitmap)
{
   ImageSequence sequence;
   sequence.addFrame({solidImage(3, 2, k_redPixel), 20ms});
   const auto still = OSurfaceBitmapFactory::getInstance().create(m_surface, sequence);
   ASSERT_NE(nullptr, still);
   EXPECT_FALSE(still->isAnimated());
   EXPECT_EQ(3u, still->pixelSize().width);
}

TEST_F(SurfaceTest, SeveralFramesMakeAMovingBitmap)
{
   ImageSequence sequence;
   sequence.addFrame({solidImage(3, 2, k_redPixel), 20ms});
   sequence.addFrame({solidImage(3, 2, k_bluePixel), 30ms});
   const auto moving = OSurfaceBitmapFactory::getInstance().create(m_surface, sequence);
   ASSERT_NE(nullptr, moving);
   EXPECT_TRUE(moving->isAnimated());
   EXPECT_EQ(20ms, moving->currentDelay());
}

TEST_F(SurfaceTest, NothingIsMadeWithoutFramesOrSurface)
{
   OSurfaceBitmapFactory& factory {OSurfaceBitmapFactory::getInstance()};
   ImageSequence sequence;
   EXPECT_EQ(nullptr, factory.create(m_surface, sequence));
   sequence.addFrame({solidImage(3, 2, k_redPixel), 20ms});

   EXPECT_EQ(nullptr, factory.create(k_invalidSurface, sequence));
}

// ---------------------------------------------------------------------------------------
// Still and continuous bitmaps
// ---------------------------------------------------------------------------------------

TEST_F(SurfaceTest, AStillBitmapNeverMoves)
{
   const auto   frame = upload(k_redPixel);
   OStillBitmap bitmap {frame.get(), {8, 4}};

   EXPECT_FALSE(bitmap.advance());
   bitmap.reset();
   EXPECT_EQ(frame.get(), bitmap.currentFrame());
   EXPECT_EQ(0ms, bitmap.currentDelay());
   EXPECT_EQ(4u, bitmap.pixelSize().height);
}

TEST(ContinuousBitmapTest, WithoutFramesItIsInert)
{
   OContinuousBitmap bitmap {{1, 1}, 0};

   EXPECT_FALSE(bitmap.isAnimated());
   EXPECT_EQ(nullptr, bitmap.currentFrame());
   EXPECT_EQ(0ms, bitmap.currentDelay());
   EXPECT_FALSE(bitmap.advance());
}

namespace
{
   // How many times 'bitmap' advances before it stops, at most 'limit'.
   int advances(ISurfaceBitmap& bitmap, int limit)
   {
      int count {0};
      while (count < limit && bitmap.advance())
         ++count;
      return count;
   }

   std::unique_ptr<OContinuousBitmap> threeFrames(std::uint32_t loops)
   {
      auto bitmap = std::make_unique<OContinuousBitmap>(D2D1_SIZE_U {1, 1}, loops);
      for (const auto delay : {10ms, 20ms, 30ms})
         bitmap->addFrame(nullptr, delay);
      return bitmap;
   }
}

TEST(ContinuousBitmapTest, WalksThroughItsFramesAndWraps)
{
   const auto bitmap = threeFrames(ImageSequence::k_loopForever);
   for (const auto delay : {10ms, 20ms, 30ms, 10ms, 20ms}) {
      EXPECT_EQ(delay, bitmap->currentDelay());
      EXPECT_TRUE(bitmap->advance());
   }

   EXPECT_EQ(1000, advances(*bitmap, 1000));
}

TEST(ContinuousBitmapTest, StopsOnTheLastFrameAfterItsLoops)
{
   const auto once = threeFrames(1);
   EXPECT_EQ(2, advances(*once, 100));
   EXPECT_EQ(30ms, once->currentDelay());
   EXPECT_FALSE(once->advance());

   EXPECT_EQ(8, advances(*threeFrames(3), 100));   // three rounds of three frames
}

TEST(ContinuousBitmapTest, ResetStartsOver)
{
   const auto bitmap = threeFrames(1);
   advances(*bitmap, 100);
   bitmap->reset();

   EXPECT_EQ(10ms, bitmap->currentDelay());
   EXPECT_EQ(2, advances(*bitmap, 100));
}

// ---------------------------------------------------------------------------------------
// Presenter
// ---------------------------------------------------------------------------------------

namespace
{
   class ImagePresenterTest : public testing::Test
   {
      protected:
         void SetUp() override
         {
            ASSERT_TRUE(O2DRenderer::getInstance().initialize());
            m_presenter.attach(m_target);
         }

         void TearDown() override
         {
            m_presenter.clear();
            O2DRenderer::getInstance().deinitialize();
         }

         static ImageSequence animation(std::uint32_t loops)
         {
            ImageSequence sequence;
            sequence.setLoopCount(loops);
            sequence.addFrame({solidImage(3, 2, k_redPixel), 40ms});
            sequence.addFrame({solidImage(3, 2, k_bluePixel), 70ms});
            return sequence;
         }

         static ImageSequence still(void)
         {
            ImageSequence sequence;
            sequence.addFrame({solidImage(5, 4, k_greenPixel), 0ms});
            return sequence;
         }

         // What the user sees: the top left pixel of the canvas.
         Pixel shown(void) const
         {
            const std::uint8_t* bytes {m_presenter.canvas().PixelBuffer().data()};
            return {bytes[0], bytes[1], bytes[2], bytes[3]};
         }

         winrt::Microsoft::UI::Xaml::Controls::Image m_target;
         OImagePresenter                             m_presenter;
   };
}

TEST_F(ImagePresenterTest, HonoursTheObjectContract)
{
   expectObjectContract(m_presenter);
}

TEST_F(ImagePresenterTest, ShowsAStillInItsOwnSize)
{
   ASSERT_TRUE(m_presenter.present(still()));

   EXPECT_EQ(k_greenPixel, shown());
   EXPECT_EQ(5.0, m_target.Width());
   EXPECT_EQ(4.0, m_target.Height());
   EXPECT_TRUE(static_cast<bool>(m_target.Source()));
}

TEST_F(ImagePresenterTest, AnEmptySequenceClearsTheScreen)
{
   m_presenter.present(still());
   EXPECT_FALSE(m_presenter.present({}));

   EXPECT_FALSE(static_cast<bool>(m_target.Source()));
   EXPECT_FALSE(static_cast<bool>(m_presenter.canvas()));
   EXPECT_TRUE(std::isnan(m_target.Width()));   // back to automatic size
}

TEST_F(ImagePresenterTest, AnAnimationStartsWithItsFirstFrame)
{
   ASSERT_TRUE(m_presenter.present(animation(ImageSequence::k_loopForever)));
   const auto timer = DispatcherTimer::latestState();
   ASSERT_NE(nullptr, timer);

   EXPECT_TRUE(timer->enabled);
   EXPECT_EQ(40ms, timer->interval);
   EXPECT_EQ(k_redPixel, shown());
}

TEST_F(ImagePresenterTest, PlaysAnAnimationWithItsOwnTiming)
{
   m_presenter.present(animation(ImageSequence::k_loopForever));
   const auto timer = DispatcherTimer::latestState();
   timer->onTick();
   EXPECT_EQ(k_bluePixel, shown());
   EXPECT_EQ(70ms, timer->interval);
   timer->onTick();
   EXPECT_EQ(k_redPixel, shown());
   EXPECT_TRUE(timer->enabled);
}

TEST_F(ImagePresenterTest, AFiniteAnimationStopsOnItsLastFrame)
{
   m_presenter.present(animation(1));
   const auto timer = DispatcherTimer::latestState();
   timer->onTick();
   timer->onTick();

   EXPECT_FALSE(timer->enabled);
   EXPECT_EQ(k_bluePixel, shown());
}

TEST_F(ImagePresenterTest, TheNextImageStopsTheOldAnimation)
{
   m_presenter.present(animation(ImageSequence::k_loopForever));
   const auto timer = DispatcherTimer::latestState();
   m_presenter.present(still());

   EXPECT_FALSE(timer->enabled);
   EXPECT_EQ(k_greenPixel, shown());
}

TEST_F(ImagePresenterTest, DestructionStopsTheTimer)
{
   auto presenter = std::make_unique<OImagePresenter>();
   presenter->attach(m_target);
   presenter->present(animation(ImageSequence::k_loopForever));
   const auto timer = DispatcherTimer::latestState();
   presenter.reset();

   EXPECT_FALSE(timer->enabled);
}

TEST_F(ImagePresenterTest, ClearingWithoutAnImageIsHarmless)
{
   OImagePresenter detached;
   EXPECT_NO_THROW(detached.clear());
   m_presenter.clear();
   m_presenter.clear();

   EXPECT_FALSE(static_cast<bool>(m_presenter.canvas()));
}
