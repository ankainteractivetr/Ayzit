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

#include "framework/GUI/Transport/OTimelineView.hpp"
#include "support/ObjectContract.hpp"

#include <numeric>

using namespace anka::GUI::Transport;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using winrt::Microsoft::UI::Xaml::Input::PointerRoutedEventArgs;
using winrt::Microsoft::UI::Xaml::Media::SolidColorBrush;
using winrt::Microsoft::UI::Xaml::UIElement;
using winrt::Microsoft::UI::Xaml::Visibility;
using winrt::Windows::Foundation::Point;
using XamlRect = winrt::Microsoft::UI::Xaml::Shapes::Rectangle;

namespace
{
   // Distinct colors make every shape recognizable by the role it was painted for.
   constexpr winrt::Windows::UI::Color colorOf(std::uint8_t id) { return {255, id, id, id}; }

   TimelineTheme makeTheme(void)
   {
      return {.well = colorOf(1), .wellBorder = colorOf(2), .gridline = colorOf(3), .tick = colorOf(4), .tickMajor = colorOf(5), .label = colorOf(6),
              .playedFill = colorOf(7), .playhead = colorOf(8), .flagFill = colorOf(9), .flagBorder = colorOf(10), .flagText = colorOf(11)};
   }

   // A 502 x 40 canvas: 500 usable pixels between the one-pixel insets.
   class TimelineViewTest : public testing::Test
   {
      protected:
         void SetUp() override
         {
            m_view.setTheme(makeTheme());
            m_view.onSeek([this](double position) { m_seeks.push_back(position); });
            m_view.onScrubStateChanged([this](bool active) { m_scrubs.push_back(active); });
            m_canvas.layout(502, 40);
            m_view.attach(m_canvas);
         }

         std::vector<XamlRect> rects(std::uint8_t color) const
         {
            std::vector<XamlRect> found;
            for (const UIElement& child : m_canvas.Children())
               if (const auto rect = child.try_as<XamlRect>(); rect && rect.Fill().as<SolidColorBrush>().Color().R == color)
                  found.push_back(rect);
            return found;
         }

         std::vector<std::wstring> labels(void) const
         {
            std::vector<std::wstring> texts;
            for (const UIElement& child : m_canvas.Children())
               if (const auto text = child.try_as<TextBlock>())
                  texts.emplace_back(text.Text());
            return texts;
         }

         Border flag(void) const { return m_canvas.Children().GetAt(m_canvas.Children().Size() - 1).as<Border>(); }
         std::wstring flagText(void) const { return std::wstring {flag().Child().as<TextBlock>().Text()}; }

         static PointerRoutedEventArgs at(float x) { return PointerRoutedEventArgs {Point {x, 20.0f}}; }

         OTimelineView       m_view;
         Canvas              m_canvas;
         std::vector<double> m_seeks;
         std::vector<bool>   m_scrubs;
   };

   using Texts = std::vector<std::wstring>;
}

TEST_F(TimelineViewTest, HonoursTheObjectContract)
{
   EXPECT_EQ(L"", m_view.getName());
   EXPECT_EQ(L"timeline", OTimelineView {L"timeline"}.getName());
   ayzit::Tests::expectObjectContract(m_view);
}

// ---------------------------------------------------------------------------------------
// Frame rate rules (free functions)
// ---------------------------------------------------------------------------------------

TEST(TimelineRangeTest, KnowsRealFrameRates)
{
   for (const double rate : {6.0, 23.976, 24.0, 30.0, 60.0, 120.0})
      EXPECT_TRUE(isPlausibleFrameRate(rate));
   for (const double rate : {0.0, -30.0, 5.99, 120.01, 1000.0, 4800.0, std::nan("")})
      EXPECT_FALSE(isPlausibleFrameRate(rate));
}

TEST(TimelineRangeTest, KeepsRealFramesAndReslicesTickRates)
{
   const TimelineRange real {makeDisplayRange(2.0, 25.0, 50.0)};
   EXPECT_EQ(25.0, real.frameRate);
   EXPECT_EQ(50.0, real.totalFrames);

   const TimelineRange ticks {makeDisplayRange(0.5, 1000.0, 500.0)};
   EXPECT_EQ(30.0, ticks.frameRate);
   EXPECT_EQ(15.0, ticks.totalFrames);
   EXPECT_EQ(0.5, ticks.durationSeconds);
}

// ---------------------------------------------------------------------------------------
// Ruler
// ---------------------------------------------------------------------------------------

TEST_F(TimelineViewTest, WithoutAClipOnlyTheWellIsVisible)
{
   EXPECT_TRUE(labels().empty());
   EXPECT_EQ(1u, rects(1).size());
   EXPECT_EQ(502.0, rects(1).front().Width());
   EXPECT_EQ(40.0, rects(1).front().Height());
   EXPECT_EQ(Visibility::Collapsed, rects(8).front().Visibility());
   EXPECT_EQ(Visibility::Collapsed, flag().Visibility());
}

TEST_F(TimelineViewTest, RulesAClipInRoundFrameNumbers)
{
   m_view.setRange({2.0, 25.0, 50.0});

   EXPECT_EQ((Texts {L"0", L"5", L"10", L"15", L"20", L"25", L"30", L"35", L"40", L"45", L"50"}), labels());
   EXPECT_EQ(11u, rects(3).size());   // one gridline per label
   EXPECT_EQ(11u, rects(5).size());
   EXPECT_EQ(40u, rects(4).size());   // the 51 frames minus the labeled ones
}

TEST_F(TimelineViewTest, TicksSpanTheUsableWidth)
{
   m_view.setRange({2.0, 25.0, 50.0});

   EXPECT_DOUBLE_EQ(1.0, Canvas::GetLeft(rects(5).front()));
   EXPECT_DOUBLE_EQ(501.0, Canvas::GetLeft(rects(5).back()));
}

// The last frame number would spill over the right edge and is pinned inside instead.
TEST_F(TimelineViewTest, TheLastLabelStaysOnTheCanvas)
{
   m_view.setRange({2.0, 25.0, 50.0});
   double left {0.0};
   for (const UIElement& child : m_canvas.Children())
      if (child.try_as<TextBlock>())
         left = Canvas::GetLeft(child);

   EXPECT_NEAR(502.0 - 2 * 5.6 - 1.0, left, 1e-9);
}

struct StepCase
{
   double       frames;
   std::wstring second;   // the label after 0, i.e. the step
   std::size_t  count;
};

class LabelStepTest : public TimelineViewTest, public testing::WithParamInterface<StepCase> {};

TEST_P(LabelStepTest, FollowsThe125Sequence)
{
   m_view.setRange({1.0, 30.0, GetParam().frames});

   ASSERT_EQ(GetParam().count, labels().size());
   EXPECT_EQ(GetParam().second, labels()[1]);
}

INSTANTIATE_TEST_CASE_P(Frames, LabelStepTest, testing::Values(
   StepCase {1, L"1", 2}, StepCase {10, L"1", 11}, StepCase {12, L"2", 7}, StepCase {24, L"5", 5}, StepCase {100, L"10", 11},
   StepCase {120, L"20", 7}, StepCase {1'000, L"100", 11}, StepCase {1'000'000, L"100000", 11}), );

TEST_F(TimelineViewTest, FractionalFrameCountsAreRounded)
{
   m_view.setRange({1.0, 30.0, 9.6});
   EXPECT_EQ(L"10", labels().back());
   m_view.setRange({1.0, 30.0, 0.4});
   EXPECT_TRUE(labels().empty());
}

TEST_F(TimelineViewTest, BrokenFrameCountsDrawNoRuler)
{
   for (const double frames : {0.0, -10.0, std::nan("")}) {
      m_view.setRange({1.0, 30.0, frames});
      EXPECT_TRUE(labels().empty());
   }
}

// Minor ticks divide a labeled step by five or two; single frames cannot be divided further.
TEST_F(TimelineViewTest, MinorTicksDivideTheLabeledStep)
{
   m_view.setRange({2.0, 25.0, 10.0});    // a label on every frame
   EXPECT_TRUE(rects(4).empty());
   m_view.setRange({2.0, 25.0, 12.0});    // labels every 2 frames, one tick between them
   EXPECT_EQ(6u, rects(4).size());
}

TEST_F(TimelineViewTest, ANarrowCanvasKeepsReadableSpacing)
{
   m_canvas.layout(102, 40);
   m_view.setRange({2.0, 25.0, 50.0});

   EXPECT_EQ((Texts {L"0", L"50"}), labels());
   EXPECT_EQ(4u, rects(4).size());
   m_canvas.layout(22, 40);   // not even the end frame fits beside the first
   EXPECT_EQ(Texts {L"0"}, labels());
}

TEST_F(TimelineViewTest, ResizingRebuildsInsteadOfAdding)
{
   m_view.setRange({2.0, 25.0, 50.0});
   const auto before = m_canvas.Children().Size();
   m_canvas.layout(502, 40);

   EXPECT_EQ(before, m_canvas.Children().Size());
   m_canvas.layout(1002, 40);
   EXPECT_EQ(1002.0, rects(1).front().Width());
}

TEST_F(TimelineViewTest, FallsBackToTheDeclaredSizeBeforeLayout)
{
   Canvas canvas;
   canvas.Width(300.0);
   canvas.Height(50.0);
   m_canvas = canvas;
   m_view.attach(canvas);
   EXPECT_EQ(300.0, rects(1).front().Width());

   m_canvas = Canvas {};   // neither laid out nor declared: NaN must not leak into a shape
   m_view.attach(m_canvas);
   EXPECT_EQ(0.0, rects(1).front().Width());
}

// ---------------------------------------------------------------------------------------
// Playhead
// ---------------------------------------------------------------------------------------

TEST_F(TimelineViewTest, ThePlayheadFollowsThePosition)
{
   m_view.setRange({2.0, 25.0, 50.0});
   m_view.setPosition(0.5);

   EXPECT_EQ(Visibility::Visible, rects(8).front().Visibility());
   EXPECT_DOUBLE_EQ(251.0 - 0.75, Canvas::GetLeft(rects(8).front()));
   EXPECT_DOUBLE_EQ(250.0, rects(7).front().Width());
   EXPECT_DOUBLE_EQ(251.0 - 17.0, Canvas::GetLeft(flag()));
   EXPECT_EQ(L"25", flagText());
}

TEST_F(TimelineViewTest, TheFlagStaysOnTheCanvasAtBothEnds)
{
   m_view.setRange({2.0, 25.0, 50.0});
   m_view.setPosition(0.0);
   EXPECT_EQ(0.0, Canvas::GetLeft(flag()));
   EXPECT_EQ(L"0", flagText());
   m_view.setPosition(1.0);
   EXPECT_EQ(502.0 - 34.0, Canvas::GetLeft(flag()));
   EXPECT_EQ(L"50", flagText());
}

TEST_F(TimelineViewTest, PositionsAreClamped)
{
   m_view.setRange({2.0, 25.0, 50.0});
   m_view.setPosition(3.0);
   EXPECT_EQ(L"50", flagText());
   m_view.setPosition(-3.0);
   EXPECT_EQ(L"0", flagText());
}

TEST_F(TimelineViewTest, ThePositionSurvivesARebuild)
{
   m_view.setPosition(0.5);
   m_view.setRange({4.0, 25.0, 100.0});

   EXPECT_EQ(L"50", flagText());
}

// ---------------------------------------------------------------------------------------
// Scrubbing
// ---------------------------------------------------------------------------------------

TEST_F(TimelineViewTest, ADragSeeksContinuously)
{
   m_view.setRange({2.0, 25.0, 50.0});
   m_canvas.raisePointerPressed(nullptr, at(251));
   m_canvas.raisePointerMoved(nullptr, at(376));
   m_canvas.raisePointerReleased(nullptr, at(376));

   EXPECT_EQ((std::vector<double> {0.5, 0.75}), m_seeks);
   EXPECT_EQ((std::vector<bool> {true, false}), m_scrubs);
   EXPECT_FALSE(m_canvas.hasCapture());
}

TEST_F(TimelineViewTest, DraggingBeyondTheEdgesClamps)
{
   m_view.setRange({2.0, 25.0, 50.0});
   m_canvas.raisePointerPressed(nullptr, at(-500));
   m_canvas.raisePointerMoved(nullptr, at(5000));

   EXPECT_EQ((std::vector<double> {0.0, 1.0}), m_seeks);
}

TEST_F(TimelineViewTest, NothingCanBeScrubbedWithoutAClip)
{
   m_canvas.raisePointerPressed(nullptr, at(100));

   EXPECT_TRUE(m_seeks.empty());
   EXPECT_TRUE(m_scrubs.empty());
}

TEST_F(TimelineViewTest, HoveringDoesNotSeek)
{
   m_view.setRange({2.0, 25.0, 50.0});
   m_canvas.raisePointerMoved(nullptr, at(100));

   EXPECT_TRUE(m_seeks.empty());
}

// The host pauses while scrubbing; a missing "ended" would leave it paused for good.
TEST_F(TimelineViewTest, EveryWayOutEndsTheScrubExactlyOnce)
{
   m_view.setRange({2.0, 25.0, 50.0});
   m_canvas.raisePointerPressed(nullptr, at(100));
   m_canvas.raisePointerCaptureLost(nullptr, at(100));
   m_canvas.raisePointerReleased(nullptr, at(100));
   EXPECT_EQ((std::vector<bool> {true, false}), m_scrubs);

   m_canvas.raisePointerPressed(nullptr, at(100));
   m_canvas.raisePointerCanceled(nullptr, at(100));
   EXPECT_EQ((std::vector<bool> {true, false, true, false}), m_scrubs);
}

TEST_F(TimelineViewTest, ASecondPointerDuringADragIsIgnored)
{
   m_view.setRange({2.0, 25.0, 50.0});
   m_canvas.raisePointerPressed(nullptr, at(100));
   m_canvas.raisePointerPressed(nullptr, at(400));

   EXPECT_EQ(1u, m_seeks.size());
   EXPECT_EQ(1u, m_scrubs.size());
}

TEST_F(TimelineViewTest, ObserversAreOptional)
{
   m_view.onSeek({});
   m_view.onScrubStateChanged({});
   m_view.setRange({2.0, 25.0, 50.0});
   m_canvas.raisePointerPressed(nullptr, at(100));
   m_canvas.raisePointerReleased(nullptr, at(100));

   EXPECT_TRUE(m_seeks.empty());
}

TEST_F(TimelineViewTest, RebindingAndDestructionUnsubscribe)
{
   Canvas other;
   {
      OTimelineView view;
      view.attach(m_canvas);
      view.attach(other);
      EXPECT_EQ(1u, m_canvas.PointerPressedHandlers());   // the fixture's own view
      EXPECT_EQ(1u, other.PointerPressedHandlers());
   }
   EXPECT_EQ(0u, other.PointerPressedHandlers());
}

// Everything may be configured before the canvas exists.
TEST(DetachedTimelineViewTest, KeepsItsStateForTheLaterCanvas)
{
   OTimelineView view;
   view.setTheme({});
   view.setRange({1.0, 30.0, 30.0});
   view.setPosition(0.5);
   Canvas canvas;
   canvas.layout(502, 40);
   view.attach(canvas);

   const Border flag {canvas.Children().GetAt(canvas.Children().Size() - 1).as<Border>()};
   EXPECT_EQ(L"15", flag.Child().as<TextBlock>().Text());
}
