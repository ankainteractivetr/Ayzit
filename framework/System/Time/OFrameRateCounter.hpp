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

#ifndef ANKA_SYSTEM_TIME_OFRAMERATECOUNTER_HPP
#define ANKA_SYSTEM_TIME_OFRAMERATECOUNTER_HPP

namespace anka::System::Time
{
   // A present-cadence frame-rate meter: every rendered frame calls tick(), and
   // framesPerSecond() reports the rate averaged over a short window so the reading
   // is steady rather than jittering each frame. Timing comes from the Win32
   // high-resolution counter (QueryPerformanceCounter), kept in the .cpp so this
   // stays a header-light value type any viewer can reuse — copyable, no cleanup.
   class OFrameRateCounter
   {
      public:

         OFrameRateCounter();

         // Fold the interval since the previous tick into the averaging window,
         // refreshing the reported rate roughly four times a second. The first
         // tick only seeds the clock.
         void tick(void);

         double framesPerSecond(void) const noexcept
         {
            return m_fps;
         }

      private:

         void accumulate(long long now);
         void refresh(void);

         static constexpr double k_windowSeconds {0.25};

         long long m_frequency {0};      // counter ticks per second
         long long m_lastTick {0};
         bool      m_haveLastTick {false};
         double    m_windowSeconds {0.0};
         int       m_windowFrames {0};
         double    m_fps {0.0};
   };
}

#endif // ANKA_SYSTEM_TIME_OFRAMERATECOUNTER_HPP
