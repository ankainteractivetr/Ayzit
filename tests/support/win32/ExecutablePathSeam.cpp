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
#include "FakeProcess.hpp"

using ayzit::Tests::FakeProcess;

FakeProcess& FakeProcess::instance(void)
{
   static FakeProcess s_instance;
   return s_instance;
}

// ---------------------------------------------------------------------------------------

// Mirrors the documented truncation rule: the buffer is filled, the return value equals its
// size and the last error says ERROR_INSUFFICIENT_BUFFER.
DWORD FakeProcess::moduleFileName(HMODULE module, LPWSTR buffer, DWORD size)
{
   const std::optional<std::wstring>& path {instance().modulePath};
   if (!path)
      return GetModuleFileNameW(module, buffer, size);

   const bool  fits {path->size() < size};
   const DWORD copied {fits ? static_cast<DWORD>(path->size()) : size - 1};
   path->copy(buffer, copied);
   buffer[copied] = L'\0';

   SetLastError(fits ? ERROR_SUCCESS : ERROR_INSUFFICIENT_BUFFER);
   return fits ? copied : size;
}

void FakeProcess::sleep(DWORD milliseconds)
{
   FakeProcess& process {instance()};
   process.sleeps.push_back(milliseconds);
   if (process.onSleep)
      process.onSleep(process.sleeps.size());
}

// ---------------------------------------------------------------------------------------
// The seam
// ---------------------------------------------------------------------------------------

#define GetModuleFileNameW ayzit::Tests::FakeProcess::moduleFileName

#include "framework/System/Process/ExecutablePath.cpp"
