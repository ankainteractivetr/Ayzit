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
#include "OFreeLookInput.hpp"

#include <windows.h>

using namespace anka::System::Input;


namespace
{
   // The high bit of the async key state is set while the key is physically down.
   bool isKeyDown(int virtualKey) noexcept
   {
      return (GetAsyncKeyState(virtualKey) & 0x8000) != 0;
   }
   // -1 with only the negative key down, +1 with only the positive, 0 for neither/both.
   float keyAxis(int negativeKey, int positiveKey) noexcept
   {
      return static_cast<float>(isKeyDown(positiveKey)) - static_cast<float>(isKeyDown(negativeKey));
   }
   // The window's client center in screen pixels -- the cursor's home each frame.
   POINT clientCentreScreen(HWND window) noexcept
   {
      RECT client {};
      GetClientRect(window, &client);

      POINT centre {(client.right - client.left) / 2, (client.bottom - client.top) / 2};
      ClientToScreen(window, &centre);

      return centre;
   }
}


// -----------------------------------------------------------------------------
void OFreeLookInput::begin(void* window) noexcept
{
   if (m_active)
      return;

   m_window       = window;
   m_active       = true;
   m_freshSession = true;

   recentreCursor();   // center the cursor and seed the anchor with its real position
   ShowCursor(FALSE);
}
// -----------------------------------------------------------------------------
void OFreeLookInput::end(void) noexcept
{
   if (!m_active)
      return;

   m_active = false;
   ShowCursor(TRUE);
}
// -----------------------------------------------------------------------------
// Read the move keys (WASD + QE, Shift to boost), whether the right button is still
// held, and the mouse look delta. The first frame of a session discards its look delta
// (any movement between begin() and now would otherwise snap the view). An inactive
// session yields an all-zero sample.
FreeLookSample OFreeLookInput::poll(void) noexcept
{
   FreeLookSample sample {};
   if (!m_active)
      return sample;

   sample.forward   = keyAxis('S', 'W');
   sample.strafe    = keyAxis('A', 'D');
   sample.lift      = keyAxis('Q', 'E');
   sample.boost     = isKeyDown(VK_SHIFT);
   sample.rightHeld = isKeyDown(VK_RBUTTON);
   readLookDelta(sample.lookX, sample.lookY);

   if (m_freshSession) { sample.lookX = 0.0f; sample.lookY = 0.0f; m_freshSession = false; }
   return sample;
}
// -----------------------------------------------------------------------------
// The mouse offset since the last warp -- measured against the cursor's REAL prior
// position (m_anchor), not the assumed center, so a warp the OS clamps or blocks (an
// off-screen window, a ClipCursor rect, a remote session) yields a small honest delta
// instead of a constant offset that would spin the view forever.
void OFreeLookInput::readLookDelta(float& outX, float& outY) noexcept
{
   POINT current {};
   GetCursorPos(&current);

   outX = static_cast<float>(current.x - m_anchorX);
   outY = static_cast<float>(current.y - m_anchorY);

   recentreCursor();
}
// -----------------------------------------------------------------------------
// Warp the cursor back to the window center (so it never reaches a screen edge), then
// read back where it ACTUALLY landed as the next frame's baseline -- the read-back is
// what makes a clamped warp self-correcting.
void OFreeLookInput::recentreCursor(void) noexcept
{
   const POINT centre {clientCentreScreen(static_cast<HWND>(m_window))};
   SetCursorPos(centre.x, centre.y);

   POINT achieved {};
   GetCursorPos(&achieved);
   m_anchorX = achieved.x;
   m_anchorY = achieved.y;
}
// -----------------------------------------------------------------------------
