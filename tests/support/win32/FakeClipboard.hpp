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

#ifndef AYZIT_TESTS_FAKE_CLIPBOARD_HPP
#define AYZIT_TESTS_FAKE_CLIPBOARD_HPP

#include <windows.h>

#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace ayzit::Tests
{
   // An in-memory clipboard: the user's real one is never opened, emptied or overwritten.
   struct FakeClipboard
   {
      int                                    busyAttempts {0};   // how often opening fails first
      std::set<UINT>                         refusedFormats;
      std::map<UINT, std::vector<std::byte>> content;
      std::vector<std::string>               log;
      HWND                                   owner {nullptr};
      bool                                   allocationFails {false};

      static FakeClipboard& instance(void);
      static void           reset(void) { instance() = {}; }

      static BOOL    openClipboard(HWND owner);
      static BOOL    emptyClipboard(void);
      static BOOL    closeClipboard(void);
      static HANDLE  setClipboardData(UINT format, HANDLE memory);
      static HGLOBAL globalAlloc(UINT flags, SIZE_T bytes);
      static void    sleep(DWORD milliseconds);
   };
}

#endif // !AYZIT_TESTS_FAKE_CLIPBOARD_HPP
