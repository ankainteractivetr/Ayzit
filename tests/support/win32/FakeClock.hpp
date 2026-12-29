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

#ifndef AYZIT_TESTS_FAKE_CLOCK_HPP
#define AYZIT_TESTS_FAKE_CLOCK_HPP

#include <windows.h>

namespace ayzit::Tests
{
   // A hand-driven performance counter and a balance of timer-resolution requests, so frame
   // rates can be checked exactly and without waiting.
   struct FakeClock
   {
      long long now {0};
      long long frequency {1'000'000};   // counter ticks per second
      int       timerRequests {0};       // timeBeginPeriod minus timeEndPeriod
      UINT      lastPeriod {0};

      static FakeClock& instance(void);
      static void       reset(void) { instance() = {}; }

      void advance(double seconds) { now += static_cast<long long>(seconds * static_cast<double>(frequency) + 0.5); }

      static BOOL queryCounter(LARGE_INTEGER* value);
      static BOOL queryFrequency(LARGE_INTEGER* value);
      static UINT beginPeriod(UINT period);
      static UINT endPeriod(UINT period);
   };
}

#endif // !AYZIT_TESTS_FAKE_CLOCK_HPP
