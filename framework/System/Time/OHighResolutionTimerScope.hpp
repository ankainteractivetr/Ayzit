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

#ifndef ANKA_SYSTEM_TIME_OHIGHRESOLUTIONTIMERSCOPE_HPP
#define ANKA_SYSTEM_TIME_OHIGHRESOLUTIONTIMERSCOPE_HPP

namespace anka::System::Time
{
   // RAII guard that raises the system timer resolution to 1 ms for its lifetime, then
   // restores it. Windows defaults the scheduler tick to ~15.6 ms, so a thread's 1 ms
   // sleeps/timeouts actually wait ~15.6 ms -- far too coarse for a render loop, where it
   // caps the frame rate (a poll meant to spin at 1 ms loses most of a 16.6 ms refresh).
   // Scope one to a render thread's run so its waits are honored at ~1 ms. The Win32 call
   // is kept in the .cpp so this header stays platform-clean. Non-copyable, non-movable.
   class OHighResolutionTimerScope
   {
      public:

         OHighResolutionTimerScope();
         ~OHighResolutionTimerScope() noexcept;

         OHighResolutionTimerScope(const OHighResolutionTimerScope&) = delete;
         OHighResolutionTimerScope& operator=(const OHighResolutionTimerScope&) = delete;
   };
}

#endif // ANKA_SYSTEM_TIME_OHIGHRESOLUTIONTIMERSCOPE_HPP
