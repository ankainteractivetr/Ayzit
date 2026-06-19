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
#include "WindowPlacement.hpp"
#include "framework/System/Windows/windows.hpp"

#include <algorithm>

namespace
{
   using anka::System::Window::WindowRect;

   // Sanity bounds for a saved rectangle. No real virtual desktop approaches a million
   // pixels, so clamping here leaves every genuine window untouched while stopping a
   // corrupt or hand-edited settings file from yielding a zero-size (invisible) window,
   // or an edge sum that overflows int in toRect (which would be undefined behavior).
   constexpr int k_minWindowSpan {160};
   constexpr int k_coordLimit    {1'000'000};

   WindowRect sanitize(WindowRect rect)
   {
      rect.x      = std::clamp(rect.x, -k_coordLimit, k_coordLimit);
      rect.y      = std::clamp(rect.y, -k_coordLimit, k_coordLimit);
      rect.width  = std::clamp(rect.width,  k_minWindowSpan, k_coordLimit);
      rect.height = std::clamp(rect.height, k_minWindowSpan, k_coordLimit);
      return rect;
   }

   RECT toRect(const WindowRect& rect)
   {
      return RECT {rect.x, rect.y, rect.x + rect.width, rect.y + rect.height};
   }

   // True while any part of `bounds` overlaps a connected monitor. DEFAULTTONULL
   // returns null only when the rectangle sits entirely off every screen.
   bool isOnSomeMonitor(const RECT& bounds)
   {
      return MonitorFromRect(&bounds, MONITOR_DEFAULTTONULL) != nullptr;
   }

   // The primary monitor's work area — the always-available fallback for when a
   // specific monitor's info cannot be read.
   RECT primaryWorkArea()
   {
      RECT work {};
      SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
      return work;
   }

   // The work area (screen minus the taskbar) of the monitor nearest `bounds`, or the
   // primary's if that monitor's info read fails (e.g. a hot-unplug race).
   RECT nearestWorkArea(const RECT& bounds)
   {
      HMONITOR monitor = MonitorFromRect(&bounds, MONITOR_DEFAULTTONEAREST);

      MONITORINFO info {sizeof(info)};
      if (!GetMonitorInfoW(monitor, &info))
         return primaryWorkArea();

      return info.rcWork;
   }

   // Slide a span of `length` (already capped to [low, high)) so it sits fully inside
   // that range, kept as close to its desired `origin` as the range allows.
   int fitWithin(int origin, int length, int low, int high)
   {
      return std::clamp(origin, low, high - length);
   }

   // Bring a stranded rectangle back onto the nearest monitor: cap the size to the
   // work area, then slide the position so the whole window is on-screen.
   WindowRect pullOntoNearestMonitor(const WindowRect& desired)
   {
      const RECT work = nearestWorkArea(toRect(desired));

      WindowRect fitted {desired};
      fitted.width  = (std::min)(desired.width,  static_cast<int>(work.right - work.left));
      fitted.height = (std::min)(desired.height, static_cast<int>(work.bottom - work.top));

      fitted.x = fitWithin(desired.x, fitted.width,  work.left, work.right);
      fitted.y = fitWithin(desired.y, fitted.height, work.top,  work.bottom);
      return fitted;
   }
}

// -----------------------------------------------------------------------------
anka::System::Window::WindowRect
anka::System::Window::ensureOnVisibleMonitor(const WindowRect& desired)
{
   const WindowRect rect = sanitize(desired);

   if (isOnSomeMonitor(toRect(rect)))
      return rect;   // still reachable — reopen exactly where it was left

   return pullOntoNearestMonitor(rect);
}
// -----------------------------------------------------------------------------
