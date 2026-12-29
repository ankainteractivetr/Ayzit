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

#include "framework/System/Window/WindowIcon.hpp"
#include "framework/System/Window/WindowPlacement.hpp"
#include "support/win32/FakeMonitors.hpp"

using anka::System::Window::applyExecutableIcon;
using anka::System::Window::ensureOnVisibleMonitor;
using anka::System::Window::WindowRect;
using ayzit::Tests::FakeMonitors;

namespace
{
   void expectRect(const WindowRect& expected, const WindowRect& actual)
   {
      EXPECT_EQ(expected.x, actual.x);
      EXPECT_EQ(expected.y, actual.y);
      EXPECT_EQ(expected.width, actual.width);
      EXPECT_EQ(expected.height, actual.height);
   }

   class WindowPlacementTest : public testing::Test
   {
      protected:
         void SetUp() override { FakeMonitors::reset(); }
         void TearDown() override { FakeMonitors::reset(); }

         FakeMonitors& m_desktop {FakeMonitors::instance()};
   };

   // A plain hidden window that is destroyed with the test.
   class HiddenWindow final
   {
      public:
         HiddenWindow() :
            m_handle {CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 10, 10, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr)}
         {}
         ~HiddenWindow() noexcept { DestroyWindow(m_handle); }

         HiddenWindow(const HiddenWindow&) = delete;
         HiddenWindow& operator=(const HiddenWindow&) = delete;

         HWND  handle(void) const { return m_handle; }
         HICON icon(WPARAM kind) const { return reinterpret_cast<HICON>(SendMessageW(m_handle, WM_GETICON, kind, 0)); }

      private:
         HWND m_handle;
   };
}

// ---------------------------------------------------------------------------------------
// Placement: a reachable window comes back verbatim
// ---------------------------------------------------------------------------------------

class ReachableRectTest : public WindowPlacementTest, public testing::WithParamInterface<WindowRect> {};

TEST_P(ReachableRectTest, IsRestoredVerbatim)
{
   expectRect(GetParam(), ensureOnVisibleMonitor(GetParam()));
}

// Partly visible is enough, even a single pixel, and a window may be larger than the screen.
INSTANTIATE_TEST_CASE_P(SingleMonitor, ReachableRectTest, testing::Values(
   WindowRect {340, 200, 1280, 720},
   WindowRect {0, 0, 1920, 1080},
   WindowRect {-100, -50, 800, 600},
   WindowRect {1919, 1079, 400, 300},
   WindowRect {-399, 10, 400, 300},
   WindowRect {-500, -500, 5000, 5000}), );

TEST_F(WindowPlacementTest, ASecondMonitorKeepsItsWindows)
{
   m_desktop.monitors.push_back({{-1280, 0, 0, 1024}, {-1280, 0, 0, 984}});

   const WindowRect saved {-1200, 100, 800, 600};
   expectRect(saved, ensureOnVisibleMonitor(saved));
}

// ---------------------------------------------------------------------------------------
// Placement: a stranded window is pulled back
// ---------------------------------------------------------------------------------------

TEST_F(WindowPlacementTest, StrandedWindowsMoveJustInsideTheWorkArea)
{
   expectRect({1120, 200, 800, 600}, ensureOnVisibleMonitor({3000, 200, 800, 600}));
   expectRect({0, 200, 800, 600}, ensureOnVisibleMonitor({-3000, 200, 800, 600}));
   expectRect({100, 0, 800, 600}, ensureOnVisibleMonitor({100, -3000, 800, 600}));
   expectRect({100, 440, 800, 600}, ensureOnVisibleMonitor({100, 3000, 800, 600}));   // above the taskbar
}

// Exactly touching the edge shares no pixel with the screen.
TEST_F(WindowPlacementTest, TouchingTheEdgeCountsAsOffScreen)
{
   expectRect({1520, 0, 400, 300}, ensureOnVisibleMonitor({1920, 0, 400, 300}));
   expectRect({0, 0, 400, 300}, ensureOnVisibleMonitor({-400, 0, 400, 300}));
}

TEST_F(WindowPlacementTest, OversizedStrandedWindowIsCappedToTheWorkArea)
{
   expectRect({0, 0, 1920, 1040}, ensureOnVisibleMonitor({5000, 5000, 4000, 4000}));
}

TEST_F(WindowPlacementTest, TheNearestMonitorIsChosen)
{
   m_desktop.monitors.push_back({{1920, 0, 3200, 1024}, {1920, 0, 3200, 984}});

   expectRect({2400, 100, 800, 600}, ensureOnVisibleMonitor({4000, 100, 800, 600}));
   expectRect({0, 100, 800, 600}, ensureOnVisibleMonitor({-4000, 100, 800, 600}));
}

TEST_F(WindowPlacementTest, FallsBackToThePrimaryWorkAreaWhenAMonitorVanishes)
{
   m_desktop.infoFails = true;

   expectRect({1120, 200, 800, 600}, ensureOnVisibleMonitor({3000, 200, 800, 600}));
}

// ---------------------------------------------------------------------------------------
// Placement: corrupt settings
// ---------------------------------------------------------------------------------------

TEST_F(WindowPlacementTest, TinyOrNegativeSizesBecomeUsable)
{
   expectRect({10, 20, 160, 160}, ensureOnVisibleMonitor({10, 20, 0, 0}));
   expectRect({10, 20, 160, 160}, ensureOnVisibleMonitor({10, 20, -500, 159}));
   expectRect({10, 20, 161, 160}, ensureOnVisibleMonitor({10, 20, 161, 160}));
}

TEST_F(WindowPlacementTest, ExtremeValuesNeverOverflow)
{
   constexpr int k_max {(std::numeric_limits<int>::max)()};
   constexpr int k_min {(std::numeric_limits<int>::min)()};

   expectRect({0, 0, 1920, 1040}, ensureOnVisibleMonitor({k_max, k_max, k_max, k_max}));
   expectRect({0, 0, 160, 160}, ensureOnVisibleMonitor({k_min, k_min, k_min, k_min}));
}

TEST(WindowRectTest, DefaultsToZero)
{
   expectRect({0, 0, 0, 0}, WindowRect {});
}

// ---------------------------------------------------------------------------------------
// Icon
// ---------------------------------------------------------------------------------------

TEST(WindowIconTest, ANullWindowIsIgnored)
{
   EXPECT_NO_THROW(applyExecutableIcon(nullptr));
}

TEST(WindowIconTest, SetsTheEmbeddedIconInBothSizes)
{
   const HiddenWindow window;
   ASSERT_NE(nullptr, window.handle());
   applyExecutableIcon(window.handle());

   EXPECT_NE(nullptr, window.icon(ICON_BIG));
   EXPECT_NE(nullptr, window.icon(ICON_SMALL));
}

TEST(WindowIconTest, AMissingResourceLeavesNoIcon)
{
   const HiddenWindow window;
   applyExecutableIcon(window.handle(), 4'242);

   EXPECT_EQ(nullptr, window.icon(ICON_BIG));
   EXPECT_EQ(nullptr, window.icon(ICON_SMALL));
}
