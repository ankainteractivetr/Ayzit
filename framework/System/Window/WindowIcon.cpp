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
#include "WindowIcon.hpp"
#include "framework/System/Windows/windows.hpp"

namespace
{
   // Loads the embedded icon at the requested pixel size. LR_SHARED returns a
   // cached, system-owned handle (never destroyed by us) — correct for an icon
   // that lives as long as the window. Standard metric sizes keep the cache happy.
   HICON loadEmbeddedIcon(int resourceId, int width, int height)
   {
      HINSTANCE module = GetModuleHandleW(nullptr);
      HANDLE icon = LoadImageW(module, MAKEINTRESOURCEW(resourceId), IMAGE_ICON,
                               width, height, LR_SHARED);

      return static_cast<HICON>(icon);
   }
}

// -----------------------------------------------------------------------------
void anka::System::Window::applyExecutableIcon(void* windowHandle, int iconResourceId)
{
   HWND window = static_cast<HWND>(windowHandle);
   if (window == nullptr)
      return;

   HICON largeIcon = loadEmbeddedIcon(iconResourceId, GetSystemMetrics(SM_CXICON),
                                      GetSystemMetrics(SM_CYICON));
   HICON smallIcon = loadEmbeddedIcon(iconResourceId, GetSystemMetrics(SM_CXSMICON),
                                      GetSystemMetrics(SM_CYSMICON));

   SendMessageW(window, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(largeIcon));
   SendMessageW(window, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(smallIcon));
}
// -----------------------------------------------------------------------------
