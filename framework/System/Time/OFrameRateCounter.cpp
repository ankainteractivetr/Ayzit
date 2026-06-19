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
#include "OFrameRateCounter.hpp"

#include <windows.h>

using namespace anka::System::Time;


namespace
{
   long long counterFrequency(void)
   {
      LARGE_INTEGER frequency {};
      QueryPerformanceFrequency(&frequency);

      return frequency.QuadPart;
   }

   long long counterNow(void)
   {
      LARGE_INTEGER now {};
      QueryPerformanceCounter(&now);

      return now.QuadPart;
   }
}


// -----------------------------------------------------------------------------
// OFrameRateCounter Implementation
// -----------------------------------------------------------------------------
OFrameRateCounter::OFrameRateCounter() :
   m_frequency {counterFrequency()}
{}
// -----------------------------------------------------------------------------
void OFrameRateCounter::tick(void)
{
   const long long now {counterNow()};
   if (!m_haveLastTick) { m_lastTick = now; m_haveLastTick = true; return; }

   accumulate(now);

   if (m_windowSeconds >= k_windowSeconds)
      refresh();
}
// -----------------------------------------------------------------------------
void OFrameRateCounter::accumulate(long long now)
{
   m_windowSeconds += static_cast<double>(now - m_lastTick) / static_cast<double>(m_frequency);
   m_lastTick = now;
   ++m_windowFrames;
}
// -----------------------------------------------------------------------------
void OFrameRateCounter::refresh(void)
{
   m_fps = static_cast<double>(m_windowFrames) / m_windowSeconds;
   m_windowSeconds = 0.0;
   m_windowFrames = 0;
}
// -----------------------------------------------------------------------------
