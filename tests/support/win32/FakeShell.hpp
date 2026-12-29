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

#ifndef AYZIT_TESTS_FAKE_SHELL_HPP
#define AYZIT_TESTS_FAKE_SHELL_HPP

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <string>
#include <vector>

namespace ayzit::Tests
{
   // The parts of the Windows shell the framework talks to. Opening a link only gets recorded
   // (no browser starts), a "file associations changed" broadcast is only counted, and the
   // known folders can be made to fail while staying real by default.
   struct FakeShell
   {
      std::vector<std::wstring> opened;
      INT_PTR                   executeResult {42};   // above 32 means success
      int                       changeNotifications {0};
      bool                      knownFoldersFail {false};

      static FakeShell& instance(void);
      static void       reset(void) { instance() = {}; }

      static HINSTANCE shellExecute(HWND owner, LPCWSTR verb, LPCWSTR file, LPCWSTR parameters, LPCWSTR directory, INT show);
      static void      changeNotify(LONG event, UINT flags, LPCVOID first, LPCVOID second);
      static HRESULT   knownFolderPath(REFKNOWNFOLDERID folder, DWORD flags, HANDLE token, PWSTR* path);
   };
}

#endif // !AYZIT_TESTS_FAKE_SHELL_HPP
