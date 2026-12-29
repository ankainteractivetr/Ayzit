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

#include "framework/Graphics/Compositor/OFramePacer.hpp"

using anka::Graphics::Compositor::OFramePacer;

namespace
{
   // Runs a render loop that looks at the clock every 'step' ticks and shows each due frame;
   // returns the number of frames shown in 'ticks'.
   int framesShown(OFramePacer& pacer, long long ticks, long long step)
   {
      int frames {0};
      for (long long now {1'000'000}; now < 1'000'000 + ticks; now += step)
         if (pacer.due(now)) {
            pacer.frameShown(now);
            ++frames;
         }
      return frames;
   }
}

TEST(FramePacerTest, TheFirstFrameIsDueAtOnce)
{
   OFramePacer pacer;
   pacer.setPeriod(100);

   EXPECT_TRUE(pacer.due(0));
   EXPECT_TRUE(pacer.due(5'000));
}

TEST(FramePacerTest, TheNextFrameWaitsForAFullPeriod)
{
   OFramePacer pacer;
   pacer.setPeriod(100);
   pacer.frameShown(1'000);

   EXPECT_FALSE(pacer.due(1'000));
   EXPECT_FALSE(pacer.due(1'099));
   EXPECT_TRUE(pacer.due(1'100));
}

// The defect this class exists for: lateness used to add up, turning 60 frames into 55.
TEST(FramePacerTest, ALateFrameDoesNotDelayTheOnesAfterIt)
{
   OFramePacer pacer;
   pacer.setPeriod(100);
   pacer.frameShown(1'000);
   pacer.frameShown(1'130);

   EXPECT_FALSE(pacer.due(1'199));
   EXPECT_TRUE(pacer.due(1'200));
}

TEST(FramePacerTest, KeepsSixtyFramesPerSecondWithAnyDrawingTime)
{
   for (const long long step : {1LL, 700LL, 1'500LL, 4'000LL, 9'000LL, 16'000LL}) {   // microseconds per loop
      OFramePacer pacer;
      pacer.setPeriod(1'000'000 / 60);
      EXPECT_NEAR(600, framesShown(pacer, 10'000'000, step), 2) << step;
   }
}

// Slower than the schedule: every loop shows its frame, and nothing is owed afterwards.
TEST(FramePacerTest, ASlowRendererShowsEveryFrameItDraws)
{
   OFramePacer pacer;
   pacer.setPeriod(100);

   EXPECT_EQ(40, framesShown(pacer, 10'000, 250));
}

TEST(FramePacerTest, APauseIsNotCaughtUpInABurst)
{
   OFramePacer pacer;
   pacer.setPeriod(100);
   pacer.frameShown(1'000);
   pacer.frameShown(9'050);

   EXPECT_FALSE(pacer.due(9'149));
   EXPECT_TRUE(pacer.due(9'150));
}

// With vsync on frames may come before the schedule asks for them.
TEST(FramePacerTest, AnEarlyFrameRestartsTheSchedule)
{
   OFramePacer pacer;
   pacer.setPeriod(100);
   pacer.frameShown(1'000);
   pacer.frameShown(1'040);

   EXPECT_FALSE(pacer.due(1'139));
   EXPECT_TRUE(pacer.due(1'140));
}

TEST(FramePacerTest, ImpossiblePeriodsCountAsOneTick)
{
   for (const long long period : {0LL, -5LL}) {
      OFramePacer pacer;
      pacer.setPeriod(period);
      pacer.frameShown(10);
      EXPECT_FALSE(pacer.due(10));
      EXPECT_TRUE(pacer.due(11));
   }
}
