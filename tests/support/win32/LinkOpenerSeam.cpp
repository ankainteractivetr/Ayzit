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
#include "FakeShell.hpp"

using ayzit::Tests::FakeShell;

FakeShell& FakeShell::instance(void)
{
   static FakeShell s_instance;
   return s_instance;
}

// ---------------------------------------------------------------------------------------

HINSTANCE FakeShell::shellExecute(HWND, LPCWSTR, LPCWSTR file, LPCWSTR, LPCWSTR, INT)
{
   instance().opened.emplace_back(file);
   return reinterpret_cast<HINSTANCE>(instance().executeResult);
}

void FakeShell::changeNotify(LONG, UINT, LPCVOID, LPCVOID)
{
   ++instance().changeNotifications;
}

HRESULT FakeShell::knownFolderPath(REFKNOWNFOLDERID folder, DWORD flags, HANDLE token, PWSTR* path)
{
   return instance().knownFoldersFail ? E_FAIL : SHGetKnownFolderPath(folder, flags, token, path);
}

// ---------------------------------------------------------------------------------------
// The seam
// ---------------------------------------------------------------------------------------

#define ShellExecuteW ayzit::Tests::FakeShell::shellExecute

#include "framework/System/Shell/OLinkOpener.cpp"
