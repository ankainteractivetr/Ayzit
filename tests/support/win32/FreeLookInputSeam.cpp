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
#include "FakeInput.hpp"

using ayzit::Tests::FakeInput;

FakeInput& FakeInput::instance(void)
{
   static FakeInput s_instance;
   return s_instance;
}

// ---------------------------------------------------------------------------------------

BOOL FakeInput::setCursorPos(int x, int y)
{
   FakeInput& input {instance()};
   ++input.warps;
   if (input.warpBlocked)
      return FALSE;

   if (input.clip) {
      x = std::clamp(x, static_cast<int>(input.clip->left), static_cast<int>(input.clip->right));
      y = std::clamp(y, static_cast<int>(input.clip->top), static_cast<int>(input.clip->bottom));
   }

   input.cursor = {x, y};
   return TRUE;
}

BOOL FakeInput::getCursorPos(POINT* point)
{
   *point = instance().cursor;
   return TRUE;
}

int FakeInput::showCursor(BOOL show)
{
   return instance().showCount += show ? 1 : -1;
}

SHORT FakeInput::getAsyncKeyState(int key)
{
   return instance().keysDown.contains(key) ? static_cast<SHORT>(0x8000) : SHORT {0};
}

BOOL FakeInput::getClientRect(HWND, RECT* rect)
{
   *rect = {0, 0, instance().clientSize.cx, instance().clientSize.cy};
   return TRUE;
}

BOOL FakeInput::clientToScreen(HWND, POINT* point)
{
   point->x += instance().windowOrigin.x;
   point->y += instance().windowOrigin.y;
   return TRUE;
}

// ---------------------------------------------------------------------------------------
// The seam: the production source is compiled right here, with its Win32 names redirected.
// ---------------------------------------------------------------------------------------

#define SetCursorPos     ayzit::Tests::FakeInput::setCursorPos
#define GetCursorPos     ayzit::Tests::FakeInput::getCursorPos
#define ShowCursor       ayzit::Tests::FakeInput::showCursor
#define GetAsyncKeyState ayzit::Tests::FakeInput::getAsyncKeyState
#define GetClientRect    ayzit::Tests::FakeInput::getClientRect
#define ClientToScreen   ayzit::Tests::FakeInput::clientToScreen

#include "framework/System/Input/OFreeLookInput.cpp"
