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

#include "framework/GUI/Viewport/IFramingPolicy.hpp"
#include "framework/GUI/Viewport/OImageViewport.hpp"
#include "support/ObjectContract.hpp"

using namespace anka::GUI::Viewport;
using winrt::Microsoft::UI::Xaml::FrameworkElement;
using winrt::Microsoft::UI::Xaml::Input::PointerRoutedEventArgs;
using winrt::Microsoft::UI::Xaml::Media::CompositeTransform;
using winrt::Microsoft::UI::Xaml::XamlRoot;
using winrt::Windows::Foundation::Point;

namespace
{
   // An 800 x 600 surface showing 'content' through the production transform.
   class ImageViewportTest : public testing::Test
   {
      protected:
         void SetUp() override
         {
            m_viewport.onZoomChanged([this](double percent) { m_zooms.push_back(percent); });
            m_content.XamlRoot(m_root);
            m_viewport.attach(m_content, m_surface);
            m_surface.layout(800, 600);
         }

         CompositeTransform transform(void) const { return m_content.RenderTransform().as<CompositeTransform>(); }

         // Pan relative to the centred position, read back from the transform.
         Point pan(const Extent& content) const
         {
            return {static_cast<float>(transform().TranslateX() - (m_surface.ActualWidth() - content.width) / 2),
                    static_cast<float>(transform().TranslateY() - (m_surface.ActualHeight() - content.height) / 2)};
         }

         void drag(Point from, Point to) const
         {
            m_surface.raisePointerPressed(nullptr, PointerRoutedEventArgs {from});
            m_surface.raisePointerMoved(nullptr, PointerRoutedEventArgs {to});
         }

         PointerRoutedEventArgs wheel(Point at, int delta) const
         {
            const PointerRoutedEventArgs args {at, false, delta};
            m_surface.raisePointerWheelChanged(nullptr, args);
            return args;
         }

         OImageViewport      m_viewport {ZoomRange {10.0, 1000.0}};
         FrameworkElement    m_content;
         FrameworkElement    m_surface;
         XamlRoot            m_root;
         std::vector<double> m_zooms;
   };

   class FixedFraming final : public IFramingPolicy
   {
      public:
         double zoomPercentFor(const Extent&, const Extent&) const override { return 250.0; }
   };
}

TEST_F(ImageViewportTest, HonoursTheObjectContract)
{
   EXPECT_EQ(L"ImageViewportObject", m_viewport.getName());
   ayzit::Tests::expectObjectContract(m_viewport);
}

// ---------------------------------------------------------------------------------------
// Framing
// ---------------------------------------------------------------------------------------

TEST_F(ImageViewportTest, SmallImagesOpenAtNativeSizeAndCentred)
{
   m_viewport.frameContent({200, 100});

   EXPECT_EQ(100.0, m_viewport.zoom());
   EXPECT_EQ(300.0, transform().TranslateX());
   EXPECT_EQ(250.0, transform().TranslateY());
   EXPECT_EQ(0.5f, m_content.RenderTransformOrigin().X);
   EXPECT_FALSE(m_viewport.isContentDraggable());
}

TEST_F(ImageViewportTest, LargeImagesOpenScaledToFit)
{
   m_viewport.frameContent({1600, 600});

   EXPECT_EQ(50.0, m_viewport.zoom());
   EXPECT_EQ(0.5, transform().ScaleX());
   EXPECT_EQ(0.5, transform().ScaleY());
   EXPECT_EQ(50.0, m_zooms.back());
}

// On a 200 % display 100 % still means one image pixel per device pixel.
TEST_F(ImageViewportTest, NativeSizeIsMeasuredInDevicePixels)
{
   m_root.RasterizationScale(2.0);
   m_viewport.frameContent({1600, 1200});

   EXPECT_EQ(100.0, m_viewport.zoom());
   EXPECT_EQ(0.5, transform().ScaleX());
   EXPECT_FALSE(m_viewport.isContentDraggable());
}

TEST_F(ImageViewportTest, FramingWaitsForTheFirstLayout)
{
   const FrameworkElement surface;
   m_viewport.attach(m_content, surface);
   m_viewport.frameContent({1600, 600});
   EXPECT_EQ(100.0, m_viewport.zoom());

   surface.layout(800, 600);
   EXPECT_EQ(50.0, m_viewport.zoom());
}

// Later resizes must not undo the user's zoom.
TEST_F(ImageViewportTest, ResizingKeepsTheZoomAndRecentres)
{
   m_viewport.frameContent({200, 100});
   m_viewport.setZoom(150.0);
   m_surface.layout(1000, 700);

   EXPECT_EQ(150.0, m_viewport.zoom());
   EXPECT_EQ(400.0, transform().TranslateX());
   EXPECT_EQ(300.0, transform().TranslateY());
}

TEST_F(ImageViewportTest, TheFramingRuleIsInjectable)
{
   OImageViewport viewport {ZoomRange {10.0, 1000.0}, std::make_unique<FixedFraming>()};
   viewport.attach(m_content, m_surface);
   viewport.frameContent({200, 100});

   EXPECT_EQ(250.0, viewport.zoom());
}

TEST_F(ImageViewportTest, TheFramingResultIsClampedToTheRange)
{
   m_viewport.frameContent({80'000, 100});

   EXPECT_EQ(10.0, m_viewport.zoom());
}

TEST_F(ImageViewportTest, ResetRestoresTheOpeningView)
{
   m_viewport.frameContent({1600, 600});
   m_viewport.setZoom(400.0);
   m_viewport.rotateClockwise();
   drag({0, 0}, {50, 50});
   m_viewport.reset();

   EXPECT_EQ(50.0, m_viewport.zoom());
   EXPECT_EQ(0.0, m_viewport.rotation());
   EXPECT_EQ(0.0, transform().Rotation());
   EXPECT_EQ(0.0f, pan({1600, 600}).X);
}

// ---------------------------------------------------------------------------------------
// Zoom and rotation
// ---------------------------------------------------------------------------------------

TEST_F(ImageViewportTest, ZoomIsClampedAndReported)
{
   for (const auto& [requested, expected] : std::initializer_list<std::pair<double, double>> {{200, 200}, {10, 10}, {9.9, 10}, {-5, 10}, {1000, 1000}, {1e9, 1000}}) {
      m_viewport.setZoom(requested);
      EXPECT_EQ(expected, m_viewport.zoom());
      EXPECT_EQ(expected, m_zooms.back());
   }
}

TEST_F(ImageViewportTest, ZoomByMultiplies)
{
   m_viewport.setZoom(100.0);
   m_viewport.zoomBy(1.5);
   EXPECT_DOUBLE_EQ(150.0, m_viewport.zoom());
   m_viewport.zoomBy(0.0);
   EXPECT_EQ(10.0, m_viewport.zoom());
}

TEST_F(ImageViewportTest, RotationWrapsAfterAFullTurn)
{
   for (const double expected : {90.0, 180.0, 270.0, 0.0, 90.0}) {
      m_viewport.rotateClockwise();
      EXPECT_EQ(expected, m_viewport.rotation());
      EXPECT_EQ(expected, transform().Rotation());
   }
}

TEST_F(ImageViewportTest, RotationSwapsTheDraggableAxis)
{
   m_viewport.frameContent({800, 100});
   EXPECT_FALSE(m_viewport.isContentDraggable());
   m_viewport.rotateClockwise();   // 100 wide, 800 tall on a 600 high surface

   EXPECT_TRUE(m_viewport.isContentDraggable());
   drag({0, 0}, {500, 500});
   EXPECT_NEAR(0.0, pan({800, 100}).X, 1e-4);
   EXPECT_NEAR(100.0, pan({800, 100}).Y, 1e-4);
}

// Commands may arrive before anything is attached or opened.
TEST(DetachedImageViewportTest, WorksWithoutElements)
{
   OImageViewport viewport {ZoomRange {10.0, 1000.0}};
   viewport.setZoom(200.0);
   viewport.rotateClockwise();
   viewport.frameContent({100, 100});
   viewport.reset();

   EXPECT_EQ(100.0, viewport.zoom());
   EXPECT_EQ(0.0, viewport.rotation());
}

// ---------------------------------------------------------------------------------------
// Dragging
// ---------------------------------------------------------------------------------------

TEST_F(ImageViewportTest, DraggingPansAnOversizedImage)
{
   m_viewport.frameContent({800, 600});
   m_viewport.setZoom(200.0);   // 1600 x 1200: may move 400 and 300
   drag({100, 100}, {150, 80});
   EXPECT_EQ(50.0f, pan({800, 600}).X);
   EXPECT_EQ(-20.0f, pan({800, 600}).Y);

   m_surface.raisePointerMoved(nullptr, PointerRoutedEventArgs {{160, 80}});   // deltas accumulate
   EXPECT_EQ(60.0f, pan({800, 600}).X);
}

TEST_F(ImageViewportTest, ThePanStopsAtTheImagesEdge)
{
   m_viewport.frameContent({800, 600});
   m_viewport.setZoom(200.0);
   drag({0, 0}, {5000, -5000});

   EXPECT_EQ(400.0f, pan({800, 600}).X);
   EXPECT_EQ(-300.0f, pan({800, 600}).Y);
}

TEST_F(ImageViewportTest, AFittingImageCannotBeDragged)
{
   m_viewport.frameContent({200, 100});
   drag({0, 0}, {50, 50});

   EXPECT_EQ(0.0f, pan({200, 100}).X);
}

TEST_F(ImageViewportTest, ZoomingOutPullsThePanBackInside)
{
   m_viewport.frameContent({800, 600});
   m_viewport.setZoom(200.0);
   drag({0, 0}, {400, 300});
   m_viewport.setZoom(100.0);

   EXPECT_EQ(0.0f, pan({800, 600}).X);
   EXPECT_EQ(0.0f, pan({800, 600}).Y);
}

TEST_F(ImageViewportTest, TheDragHoldsThePointerUntilRelease)
{
   m_viewport.frameContent({800, 600});
   m_viewport.setZoom(200.0);
   drag({0, 0}, {10, 0});
   EXPECT_TRUE(m_surface.hasCapture());
   m_surface.raisePointerReleased(nullptr, PointerRoutedEventArgs {{10, 0}});
   EXPECT_FALSE(m_surface.hasCapture());

   m_surface.raisePointerMoved(nullptr, PointerRoutedEventArgs {{300, 0}});
   EXPECT_EQ(10.0f, pan({800, 600}).X);
}

TEST_F(ImageViewportTest, LosingTheCaptureEndsTheDrag)
{
   m_viewport.frameContent({800, 600});
   m_viewport.setZoom(200.0);
   drag({0, 0}, {10, 0});
   m_surface.raisePointerCaptureLost(nullptr, PointerRoutedEventArgs {{10, 0}});
   m_surface.raisePointerMoved(nullptr, PointerRoutedEventArgs {{300, 0}});

   EXPECT_EQ(10.0f, pan({800, 600}).X);
}

TEST_F(ImageViewportTest, OnlyTheLeftButtonDrags)
{
   m_viewport.frameContent({800, 600});
   m_viewport.setZoom(200.0);
   const PointerRoutedEventArgs args {Point {0, 0}, false};
   m_surface.raisePointerPressed(nullptr, args);
   m_surface.raisePointerMoved(nullptr, PointerRoutedEventArgs {{50, 0}});

   EXPECT_FALSE(args.Handled());
   EXPECT_EQ(0.0f, pan({800, 600}).X);
}

TEST_F(ImageViewportTest, ARefusedCaptureStartsNoDrag)
{
   m_viewport.frameContent({800, 600});
   m_viewport.setZoom(200.0);
   m_surface.captureGranted(false);
   drag({0, 0}, {50, 0});

   EXPECT_EQ(0.0f, pan({800, 600}).X);
}

// ---------------------------------------------------------------------------------------
// Wheel
// ---------------------------------------------------------------------------------------

TEST_F(ImageViewportTest, OneNotchIsOneZoomStep)
{
   m_viewport.frameContent({200, 100});
   EXPECT_TRUE(wheel({400, 300}, 120).Handled());
   EXPECT_NEAR(115.0, m_viewport.zoom(), 1e-9);
   wheel({400, 300}, -120);
   EXPECT_NEAR(100.0, m_viewport.zoom(), 1e-9);
   wheel({400, 300}, 60);   // a smooth wheel's half notch
   EXPECT_NEAR(100.0 * std::sqrt(1.15), m_viewport.zoom(), 1e-9);
}

// The image point under the cursor must not move while zooming.
TEST_F(ImageViewportTest, TheWheelZoomsTowardsTheCursor)
{
   m_viewport.frameContent({800, 600});
   m_viewport.setZoom(300.0);
   const double before {(600.0 - 400.0 - pan({800, 600}).X) / transform().ScaleX()};
   wheel({600, 300}, 120);
   const double after {(600.0 - 400.0 - pan({800, 600}).X) / transform().ScaleX()};

   EXPECT_NEAR(before, after, 1e-4);
   EXPECT_LT(pan({800, 600}).X, 0.0f);
}

TEST_F(ImageViewportTest, TheWheelAtTheZoomLimitDoesNotPan)
{
   m_viewport.frameContent({800, 600});
   m_viewport.setZoom(1000.0);
   wheel({700, 500}, 120);

   EXPECT_EQ(1000.0, m_viewport.zoom());
   EXPECT_EQ(0.0f, pan({800, 600}).X);
}

// ---------------------------------------------------------------------------------------
// Binding
// ---------------------------------------------------------------------------------------

TEST_F(ImageViewportTest, RebindingReleasesTheOldSurface)
{
   const FrameworkElement other;
   m_viewport.attach(m_content, other);

   EXPECT_EQ(0u, m_surface.PointerPressedHandlers());
   EXPECT_EQ(0u, m_surface.SizeChangedHandlers());
   EXPECT_EQ(1u, other.PointerPressedHandlers());
   EXPECT_EQ(1u, other.PointerWheelChangedHandlers());
}

// The handlers hold a raw pointer to the viewport.
TEST_F(ImageViewportTest, DestructionUnsubscribes)
{
   const FrameworkElement surface;
   {
      OImageViewport viewport {ZoomRange {10.0, 1000.0}};
      viewport.attach(m_content, surface);
      EXPECT_EQ(1u, surface.PointerMovedHandlers());
   }
   EXPECT_EQ(0u, surface.PointerMovedHandlers());
   EXPECT_EQ(0u, surface.SizeChangedHandlers());
}
