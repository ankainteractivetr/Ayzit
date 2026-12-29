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
#include "FakeMonitors.hpp"

using ayzit::Tests::FakeMonitors;

namespace
{
   // Handles are one-based indices, so the first monitor is not mistaken for "none".
   HMONITOR handleOf(std::size_t index) { return reinterpret_cast<HMONITOR>(index + 1); }

   long long gap(long lowA, long highA, long lowB, long highB)
   {
      return (std::max)({0LL, static_cast<long long>(lowB) - highA, static_cast<long long>(lowA) - highB});
   }

   long long distance(const RECT& a, const RECT& b)
   {
      const long long dx {gap(a.left, a.right, b.left, b.right)};
      const long long dy {gap(a.top, a.bottom, b.top, b.bottom)};

      return dx * dx + dy * dy;
   }
}

// ---------------------------------------------------------------------------------------

FakeMonitors& FakeMonitors::instance(void)
{
   static FakeMonitors s_instance;
   return s_instance;
}

// ---------------------------------------------------------------------------------------

HMONITOR FakeMonitors::monitorFromRect(const RECT* rect, DWORD flags)
{
   const std::vector<Monitor>& monitors {instance().monitors};
   RECT overlap {};
   for (std::size_t i {0}; i < monitors.size(); ++i)
      if (IntersectRect(&overlap, rect, &monitors[i].bounds))
         return handleOf(i);

   if (flags == MONITOR_DEFAULTTONULL)
      return nullptr;

   const auto nearer = [rect](const Monitor& a, const Monitor& b) { return distance(*rect, a.bounds) < distance(*rect, b.bounds); };
   return handleOf(static_cast<std::size_t>(std::min_element(monitors.begin(), monitors.end(), nearer) - monitors.begin()));
}

BOOL FakeMonitors::getMonitorInfo(HMONITOR monitor, MONITORINFO* info)
{
   if (instance().infoFails || info->cbSize != sizeof(MONITORINFO))
      return FALSE;

   const Monitor& found {instance().monitors.at(reinterpret_cast<std::size_t>(monitor) - 1)};
   info->rcMonitor = found.bounds;
   info->rcWork    = found.work;
   return TRUE;
}

BOOL FakeMonitors::systemParametersInfo(UINT, UINT, void* data, UINT)
{
   *static_cast<RECT*>(data) = instance().monitors.front().work;
   return TRUE;
}

// ---------------------------------------------------------------------------------------
// The seam
// ---------------------------------------------------------------------------------------

#define MonitorFromRect       ayzit::Tests::FakeMonitors::monitorFromRect
#undef  GetMonitorInfoW
#define GetMonitorInfoW       ayzit::Tests::FakeMonitors::getMonitorInfo
#define SystemParametersInfoW ayzit::Tests::FakeMonitors::systemParametersInfo

#include "framework/System/Window/WindowPlacement.cpp"
