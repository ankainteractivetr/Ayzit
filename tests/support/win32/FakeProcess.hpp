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

#ifndef AYZIT_TESTS_FAKE_PROCESS_HPP
#define AYZIT_TESTS_FAKE_PROCESS_HPP

#include <windows.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ayzit::Tests
{
   // Process-level calls that are real by default and can be scripted per test: the module path
   // (to try a very long install path) and Sleep (to skip the channel's retry waits).
   struct FakeProcess
   {
      std::optional<std::wstring>  modulePath;     // unset = ask Windows
      std::vector<DWORD>           sleeps;
      std::function<void(size_t)>  onSleep;        // called with the running number of sleeps

      static FakeProcess& instance(void);
      static void         reset(void) { instance() = {}; }

      static DWORD moduleFileName(HMODULE module, LPWSTR buffer, DWORD size);
      static void  sleep(DWORD milliseconds);
   };
}

#endif // !AYZIT_TESTS_FAKE_PROCESS_HPP
