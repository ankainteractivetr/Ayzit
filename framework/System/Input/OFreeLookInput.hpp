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

#ifndef ANKA_SYSTEM_INPUT_OFREELOOKINPUT_HPP
#define ANKA_SYSTEM_INPUT_OFREELOOKINPUT_HPP

namespace anka::System::Input
{
   // One frame's worth of free-look intent, read straight off the physical keyboard
   // and mouse. The three move axes are unit-less in [-1, 1] (a key is either pressed
   // or not); the look deltas are raw mouse pixels since the last poll; boost asks for
   // a faster move. The caller scales these into world-space camera motion -- this
   // struct carries intent, not distance.
   struct FreeLookSample
   {
      float forward   {0.0f};   // +W / -S, along the look ray
      float strafe    {0.0f};   // +D / -A, along the right axis
      float lift      {0.0f};   // +E / -Q, along world up
      float lookX     {0.0f};   // mouse dx in pixels (yaw)
      float lookY     {0.0f};   // mouse dy in pixels (pitch)
      bool  boost     {false};  // Shift held
      bool  rightHeld {false};  // the right mouse button is still down (the hold gesture)
   };

   // A first-person free-look input session over the Win32 mouse + keyboard. While a
   // session is active it owns the cursor: each poll() reads the mouse offset from the
   // window center (the look delta) then warps the cursor back, so the mouse can turn
   // the view forever without hitting a screen edge, and the cursor is hidden for the
   // duration. Movement keys are sampled with the async key state, the frame-by-frame
   // model a fly camera wants. Win32 is kept in the .cpp so this header stays free of
   // <windows.h>; the window is held as an opaque handle (an HWND).
   class OFreeLookInput
   {
      public:

         // Start a session on 'window' (an HWND): hide the cursor and center it so the
         // first poll() reads a zero delta. A no-op if a session is already running.
         void begin(void* window) noexcept;

         // End the session and restore the cursor. Safe to call when inactive.
         void end(void) noexcept;

         bool active(void) const noexcept { return m_active; }

         // Sample this frame's keys and mouse delta, recentering the cursor. Returns an
         // all-zero sample when no session is active.
         FreeLookSample poll(void) noexcept;

      private:

         void readLookDelta(float& outX, float& outY) noexcept;
         void recentreCursor(void) noexcept;

         void* m_window {nullptr};
         bool  m_active {false};
         bool  m_freshSession {false};   // discard the first frame's look delta (no entry snap)
         long  m_anchorX {0};            // the cursor's real position after the last warp -- the
         long  m_anchorY {0};            // baseline the next delta measures from (clamp-proof)
   };
}

#endif // ANKA_SYSTEM_INPUT_OFREELOOKINPUT_HPP
