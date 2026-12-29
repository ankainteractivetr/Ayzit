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
#include "FakeClock.hpp"

using ayzit::Tests::FakeClock;

FakeClock& FakeClock::instance(void)
{
   static FakeClock s_instance;
   return s_instance;
}

// ---------------------------------------------------------------------------------------

BOOL FakeClock::queryCounter(LARGE_INTEGER* value)
{
   value->QuadPart = instance().now;
   return TRUE;
}

BOOL FakeClock::queryFrequency(LARGE_INTEGER* value)
{
   value->QuadPart = instance().frequency;
   return TRUE;
}

UINT FakeClock::beginPeriod(UINT period)
{
   ++instance().timerRequests;
   return instance().lastPeriod = period, 0;
}

UINT FakeClock::endPeriod(UINT period)
{
   --instance().timerRequests;
   return instance().lastPeriod = period, 0;
}

// ---------------------------------------------------------------------------------------
// The seam
// ---------------------------------------------------------------------------------------

#define QueryPerformanceCounter   ayzit::Tests::FakeClock::queryCounter
#define QueryPerformanceFrequency ayzit::Tests::FakeClock::queryFrequency

#include "framework/System/Time/OFrameRateCounter.cpp"
