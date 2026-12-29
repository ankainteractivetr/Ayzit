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

#include "framework/Graphics/Animation/PlaybackCue.hpp"

using namespace std::chrono_literals;
using anka::Graphics::Animation::PlaybackCue;

namespace
{
   constexpr PlaybackCue::Clock::time_point k_stamp {10s};
}

TEST(PlaybackCueTest, StartsAsAHeldBindPose)
{
   const PlaybackCue cue;

   EXPECT_EQ(-1, cue.clip);
   EXPECT_EQ(0.0, cue.secondsAt(k_stamp));
}

TEST(PlaybackCueTest, AHeldCueNeverMoves)
{
   const PlaybackCue cue {0, 1.25, 0.0, k_stamp};

   EXPECT_EQ(1.25, cue.secondsAt(k_stamp));
   EXPECT_EQ(1.25, cue.secondsAt(k_stamp + 1h));
}

TEST(PlaybackCueTest, RunsAtItsRateInBothDirections)
{
   for (const double rate : {1.0, 0.25, 2.0, -2.0}) {
      const PlaybackCue cue {0, 5.0, rate, k_stamp};
      EXPECT_NEAR(5.0 + rate * 0.5, cue.secondsAt(k_stamp + 500ms), 1e-12) << rate;
   }
}

// One second of 60 fps drawing from a single cue: 60 different poses, evenly spaced.
TEST(PlaybackCueTest, EveryFrameGetsItsOwnTime)
{
   const PlaybackCue cue {0, 0.0, 1.0, k_stamp};
   for (int frame {1}; frame <= 60; ++frame)
      EXPECT_NEAR(frame / 60.0, cue.secondsAt(k_stamp + std::chrono::nanoseconds {frame * 1'000'000'000LL / 60}), 1e-8);
}

// Going back below zero is the sampler's business: it loops there too.
TEST(PlaybackCueTest, TheTimeIsNotFolded)
{
   const PlaybackCue cue {0, 0.1, -1.0, k_stamp};

   EXPECT_NEAR(-0.9, cue.secondsAt(k_stamp + 1s), 1e-12);
}

TEST(PlaybackCueTest, AnInstantBeforeTheStampCountsAsTheStamp)
{
   const PlaybackCue cue {0, 3.0, 1.0, k_stamp};

   EXPECT_EQ(3.0, cue.secondsAt(k_stamp - 1s));
}
