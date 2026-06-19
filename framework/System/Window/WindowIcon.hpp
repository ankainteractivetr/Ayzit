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

#ifndef ANKA_SYSTEM_WINDOW_WINDOWICON_HPP
#define ANKA_SYSTEM_WINDOW_WINDOWICON_HPP

namespace anka::System::Window
{
   // The conventional resource id of an executable's primary icon: a single icon
   // resource carrying the lowest numeric id is the one the shell treats as the
   // application icon ("<exe>,0"). Apps embed theirs under this id (see the .rc).
   inline constexpr int k_applicationIconId {1};

   // Assigns the executable's embedded icon (resource `iconResourceId`) as the
   // window's large and small icons via WM_SETICON, so the taskbar, Alt+Tab and
   // the window frame show the app icon. WinUI desktop windows do not inherit the
   // executable icon on their own — without this they show a blank placeholder.
   //
   // `windowHandle` is the top-level HWND passed as an opaque pointer, so this
   // header stays free of <Windows.h>. A null handle is a no-op. The icons are
   // loaded shared (LR_SHARED) and live for the process, needing no teardown.
   void applyExecutableIcon(void* windowHandle, int iconResourceId = k_applicationIconId);
}

#endif // ANKA_SYSTEM_WINDOW_WINDOWICON_HPP
