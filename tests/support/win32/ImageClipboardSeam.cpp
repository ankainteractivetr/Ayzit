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
#include "FakeClipboard.hpp"

using ayzit::Tests::FakeClipboard;

FakeClipboard& FakeClipboard::instance(void)
{
   static FakeClipboard s_instance;
   return s_instance;
}

// ---------------------------------------------------------------------------------------

BOOL FakeClipboard::openClipboard(HWND owner)
{
   FakeClipboard& clipboard {instance()};
   if (clipboard.busyAttempts > 0) {
      --clipboard.busyAttempts;
      return FALSE;
   }

   clipboard.owner = owner;
   clipboard.log.push_back("open");
   return TRUE;
}

BOOL FakeClipboard::emptyClipboard(void)
{
   instance().content.clear();
   instance().log.push_back("empty");
   return TRUE;
}

BOOL FakeClipboard::closeClipboard(void)
{
   instance().log.push_back("close");
   return TRUE;
}

// Like the real call, success transfers ownership of the block: it is copied out and freed.
HANDLE FakeClipboard::setClipboardData(UINT format, HANDLE memory)
{
   if (instance().refusedFormats.contains(format))
      return nullptr;

   const auto* bytes = static_cast<const std::byte*>(GlobalLock(memory));
   instance().content[format].assign(bytes, bytes + GlobalSize(memory));
   GlobalUnlock(memory);
   GlobalFree(memory);

   return memory;
}

HGLOBAL FakeClipboard::globalAlloc(UINT flags, SIZE_T bytes)
{
   return instance().allocationFails ? nullptr : GlobalAlloc(flags, bytes);
}

void FakeClipboard::sleep(DWORD)
{
   instance().log.push_back("wait");
}

// ---------------------------------------------------------------------------------------
// The seam
// ---------------------------------------------------------------------------------------

#define OpenClipboard    ayzit::Tests::FakeClipboard::openClipboard
#define EmptyClipboard   ayzit::Tests::FakeClipboard::emptyClipboard
#define CloseClipboard   ayzit::Tests::FakeClipboard::closeClipboard
#define SetClipboardData ayzit::Tests::FakeClipboard::setClipboardData
#define GlobalAlloc      ayzit::Tests::FakeClipboard::globalAlloc
#define Sleep            ayzit::Tests::FakeClipboard::sleep

#include "framework/System/Clipboard/OImageClipboard.cpp"
