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
#include "ExecutablePath.hpp"
#include "framework/System/Windows/windows.hpp"

#include <vector>

// -----------------------------------------------------------------------------
std::filesystem::path anka::System::Process::executablePath(void)
{
   // Grow until the full path fits. A fixed MAX_PATH buffer silently truncates
   // a deep install path (long OneDrive / nested folders), and that mangled
   // path gets baked into the shell "Convert with Ayzit" command so it fails.
   std::vector<wchar_t> buffer(MAX_PATH);
   for (;;)
   {
      const DWORD len = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
      const bool truncated = (len == buffer.size()) && (GetLastError() == ERROR_INSUFFICIENT_BUFFER);
      if (!truncated)
         return std::filesystem::path {std::wstring {buffer.data(), len}};

      buffer.resize(buffer.size() * 2);
   }
}
// -----------------------------------------------------------------------------
std::filesystem::path anka::System::Process::executableDirectory(void)
{
   return executablePath().parent_path();
}
// -----------------------------------------------------------------------------
