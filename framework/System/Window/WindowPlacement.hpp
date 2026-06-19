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

#ifndef ANKA_SYSTEM_WINDOW_WINDOWPLACEMENT_HPP
#define ANKA_SYSTEM_WINDOW_WINDOWPLACEMENT_HPP

namespace anka::System::Window
{
   // A window rectangle in physical screen pixels on the Win32 virtual desktop —
   // the same coordinate space WinUI's AppWindow position/size and MoveAndResize
   // use, so a saved rectangle round-trips through here with no DPI conversion.
   struct WindowRect
   {
      int x      {0};
      int y      {0};
      int width  {0};
      int height {0};
   };

   // Returns `desired` UNCHANGED whenever any part of it still falls on a connected
   // monitor — so the window reopens exactly where it was left, on whichever monitor
   // that is, never yanked toward the primary. Only when the rectangle has landed
   // fully off every screen (a monitor unplugged since it was saved, which would
   // strand a custom-chrome window with no grabbable edge) is it pulled back onto the
   // nearest monitor's work area — size capped, position slid fully into view — so it
   // can never be lost. The common case is a verbatim restore; this is the safety net.
   WindowRect ensureOnVisibleMonitor(const WindowRect& desired);
}

#endif // ANKA_SYSTEM_WINDOW_WINDOWPLACEMENT_HPP
