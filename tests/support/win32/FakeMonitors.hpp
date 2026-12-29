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

#ifndef AYZIT_TESTS_FAKE_MONITORS_HPP
#define AYZIT_TESTS_FAKE_MONITORS_HPP

#include <windows.h>

#include <vector>

namespace ayzit::Tests
{
   // A virtual desktop made of any monitors a test wants, so multi-monitor rules can be checked
   // on a machine with a single screen.
   struct FakeMonitors
   {
      struct Monitor
      {
         RECT bounds;
         RECT work;     // bounds minus the taskbar
      };

      std::vector<Monitor> monitors {{{0, 0, 1920, 1080}, {0, 0, 1920, 1040}}};
      bool                 infoFails {false};   // a hot-unplug race

      static FakeMonitors& instance(void);
      static void          reset(void) { instance() = {}; }

      static HMONITOR monitorFromRect(const RECT* rect, DWORD flags);
      static BOOL     getMonitorInfo(HMONITOR monitor, MONITORINFO* info);
      static BOOL     systemParametersInfo(UINT action, UINT parameter, void* data, UINT flags);
   };
}

#endif // !AYZIT_TESTS_FAKE_MONITORS_HPP
