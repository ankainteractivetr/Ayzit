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

#include "framework/System/Time/OFrameRateCounter.hpp"
#include "framework/System/Time/OHighResolutionTimerScope.hpp"
#include "framework/System/Time/UnixTime.hpp"
#include "support/win32/FakeClock.hpp"

#include <type_traits>

using namespace anka::System::Time;
using ayzit::Tests::FakeClock;

namespace
{
   constexpr std::uint64_t k_epochTicks {116'444'736'000'000'000ULL};   // 1970 counted from 1601

   FILETIME fileTime(std::uint64_t ticks)
   {
      return {static_cast<DWORD>(ticks), static_cast<DWORD>(ticks >> 32)};
   }

   class FrameRateTest : public testing::Test
   {
      protected:
         void SetUp() override { FakeClock::reset(); }

         // Ticks 'frames' times with a constant frame time.
         static void run(OFrameRateCounter& counter, int frames, double secondsPerFrame)
         {
            for (int i {0}; i < frames; ++i) {
               FakeClock::instance().advance(secondsPerFrame);
               counter.tick();
            }
         }
   };
}

// ---------------------------------------------------------------------------------------
// Unix time
// ---------------------------------------------------------------------------------------

TEST(UnixTimeTest, ConvertsKnownInstants)
{
   EXPECT_EQ(0, toUnixSeconds(fileTime(k_epochTicks)));
   EXPECT_EQ(1, toUnixSeconds(fileTime(k_epochTicks + 10'000'000)));
   EXPECT_EQ(946'684'800, toUnixSeconds(fileTime(k_epochTicks + 946'684'800ULL * 10'000'000)));       // 2000-01-01
   EXPECT_EQ(4'294'967'296, toUnixSeconds(fileTime(k_epochTicks + 4'294'967'296ULL * 10'000'000)));   // beyond 32 bits
}

TEST(UnixTimeTest, DropsFractionsOfASecond)
{
   EXPECT_EQ(0, toUnixSeconds(fileTime(k_epochTicks + 9'999'999)));
}

TEST(UnixTimeTest, InstantsBefore1970AreNegative)
{
   EXPECT_EQ(-1, toUnixSeconds(fileTime(k_epochTicks - 10'000'000)));
   EXPECT_EQ(-11'644'473'600, toUnixSeconds(fileTime(0)));   // 1601, the FILETIME origin
}

TEST(UnixTimeTest, AgreesWithASystemCalendarDate)
{
   const SYSTEMTIME date {2026, 12, 0, 29, 12, 30, 15, 0};
   FILETIME         converted {};
   ASSERT_TRUE(SystemTimeToFileTime(&date, &converted));

   using namespace std::chrono;
   const auto expected = sys_days {year {2026} / 12 / 29} + hours {12} + minutes {30} + seconds {15};
   EXPECT_EQ(duration_cast<seconds>(expected.time_since_epoch()).count(), toUnixSeconds(converted));
}

TEST(UnixTimeTest, CurrentTimeMatchesTheStandardClock)
{
   const std::int64_t before {std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count()};
   const std::int64_t now {currentUnixSeconds()};

   EXPECT_GE(now, before);
   EXPECT_LE(now, before + 2);
}

// ---------------------------------------------------------------------------------------
// Frame rate
// ---------------------------------------------------------------------------------------

TEST_F(FrameRateTest, ReadsZeroUntilTheFirstWindowIsFull)
{
   OFrameRateCounter counter;
   EXPECT_EQ(0.0, counter.framesPerSecond());

   counter.tick();
   run(counter, 10, 0.02);   // 0.2 s, still short of the 0.25 s window
   EXPECT_EQ(0.0, counter.framesPerSecond());
}

TEST_F(FrameRateTest, MeasuresSteadyRates)
{
   for (const double fps : {10.0, 50.0, 100.0, 1000.0}) {
      OFrameRateCounter counter;
      counter.tick();
      run(counter, static_cast<int>(fps), 1.0 / fps);
      EXPECT_NEAR(fps, counter.framesPerSecond(), fps * 0.01);
   }
}

// The first tick only seeds the clock: the time before it must not count as a frame.
TEST_F(FrameRateTest, IdleTimeBeforeTheFirstTickIsIgnored)
{
   OFrameRateCounter counter;
   FakeClock::instance().advance(100.0);
   counter.tick();
   run(counter, 20, 0.02);

   EXPECT_NEAR(50.0, counter.framesPerSecond(), 0.5);
}

TEST_F(FrameRateTest, AveragesAnUnevenWindow)
{
   OFrameRateCounter counter;
   counter.tick();
   run(counter, 1, 0.05);
   run(counter, 1, 0.20);   // two frames in 0.25 s

   EXPECT_NEAR(8.0, counter.framesPerSecond(), 1e-6);
}

TEST_F(FrameRateTest, HoldsTheValueUntilTheNextWindowThenFollows)
{
   OFrameRateCounter counter;
   counter.tick();
   run(counter, 5, 0.05);
   EXPECT_NEAR(20.0, counter.framesPerSecond(), 0.01);

   run(counter, 20, 0.01);
   EXPECT_NEAR(20.0, counter.framesPerSecond(), 0.01);   // 0.20 s: old reading stays
   run(counter, 10, 0.01);
   EXPECT_NEAR(100.0, counter.framesPerSecond(), 0.5);
}

TEST_F(FrameRateTest, ALongStallReadsAsAVeryLowRate)
{
   OFrameRateCounter counter;
   counter.tick();
   run(counter, 1, 10.0);

   EXPECT_NEAR(0.1, counter.framesPerSecond(), 1e-6);
}

// Identical timestamps (a clock coarser than the frame) must not divide by zero.
TEST_F(FrameRateTest, AFrozenClockNeverRefreshes)
{
   OFrameRateCounter counter;
   for (int i {0}; i < 1'000; ++i)
      counter.tick();

   EXPECT_EQ(0.0, counter.framesPerSecond());
}

TEST_F(FrameRateTest, CopiesContinueIndependently)
{
   OFrameRateCounter counter;
   counter.tick();
   run(counter, 5, 0.05);
   OFrameRateCounter copy {counter};
   run(copy, 50, 0.01);

   EXPECT_NEAR(20.0, counter.framesPerSecond(), 0.01);
   EXPECT_NEAR(100.0, copy.framesPerSecond(), 0.5);
}

// ---------------------------------------------------------------------------------------
// Timer resolution
// ---------------------------------------------------------------------------------------

TEST(HighResolutionTimerScopeTest, RequestsOneMillisecondForItsLifetime)
{
   static_assert(!std::is_copy_constructible_v<OHighResolutionTimerScope>);
   static_assert(!std::is_move_constructible_v<OHighResolutionTimerScope>);

   FakeClock::reset();
   {
      const OHighResolutionTimerScope outer;
      EXPECT_EQ(1, FakeClock::instance().timerRequests);
      EXPECT_EQ(1u, FakeClock::instance().lastPeriod);
      const OHighResolutionTimerScope inner;
      EXPECT_EQ(2, FakeClock::instance().timerRequests);
   }
   EXPECT_EQ(0, FakeClock::instance().timerRequests);
}
