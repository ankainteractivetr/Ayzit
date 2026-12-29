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

#ifndef AYZIT_TESTS_FAKE_INPUT_HPP
#define AYZIT_TESTS_FAKE_INPUT_HPP

#include <windows.h>

#include <optional>
#include <set>

namespace ayzit::Tests
{
   // Simulated mouse and keyboard. OFreeLookInput warps and hides the cursor, which no test may
   // do to the person sitting at the machine, so its Win32 calls are redirected here by the
   // seam file FreeLookInputSeam.cpp.
   struct FakeInput
   {
      POINT               cursor {0, 0};
      POINT               windowOrigin {0, 0};
      SIZE                clientSize {800, 600};
      std::set<int>       keysDown;
      std::optional<RECT> clip;             // the area the OS confines the cursor to
      bool                warpBlocked {false};
      int                 showCount {0};    // net ShowCursor balance
      int                 warps {0};

      static FakeInput& instance(void);
      static void       reset(void) { instance() = {}; }

      // The Win32 look-alikes the seam maps onto.
      static BOOL  setCursorPos(int x, int y);
      static BOOL  getCursorPos(POINT* point);
      static int   showCursor(BOOL show);
      static SHORT getAsyncKeyState(int key);
      static BOOL  getClientRect(HWND window, RECT* rect);
      static BOOL  clientToScreen(HWND window, POINT* point);
   };
}

#endif // !AYZIT_TESTS_FAKE_INPUT_HPP
