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

#include "framework/System/Input/OFreeLookInput.hpp"
#include "support/win32/FakeInput.hpp"

using anka::System::Input::FreeLookSample;
using anka::System::Input::OFreeLookInput;
using ayzit::Tests::FakeInput;

namespace
{
   class FreeLookInputTest : public testing::Test
   {
      protected:
         void SetUp() override { FakeInput::reset(); }

         // Starts a session and consumes the first sample, whose look delta is discarded.
         void beginSettled(void)
         {
            m_input.begin(nullptr);
            m_input.poll();
         }

         FakeInput&     m_world {FakeInput::instance()};
         OFreeLookInput m_input;
   };

   void expectZero(const FreeLookSample& sample)
   {
      EXPECT_EQ(0.0f, sample.forward);
      EXPECT_EQ(0.0f, sample.strafe);
      EXPECT_EQ(0.0f, sample.lift);
      EXPECT_EQ(0.0f, sample.lookX);
      EXPECT_EQ(0.0f, sample.lookY);
      EXPECT_FALSE(sample.boost);
      EXPECT_FALSE(sample.rightHeld);
   }
}

// ---------------------------------------------------------------------------------------
// Session
// ---------------------------------------------------------------------------------------

TEST_F(FreeLookInputTest, InactiveSessionTouchesNothing)
{
   m_world.keysDown = {'W', VK_SHIFT, VK_RBUTTON};
   m_world.cursor   = {123, 45};

   EXPECT_FALSE(m_input.active());
   expectZero(m_input.poll());
   m_input.end();

   EXPECT_EQ(0, m_world.warps);
   EXPECT_EQ(0, m_world.showCount);
   EXPECT_EQ(123, m_world.cursor.x);
}

TEST_F(FreeLookInputTest, BeginHidesAndCentresTheCursor)
{
   m_world.windowOrigin = {100, 50};
   m_input.begin(nullptr);

   EXPECT_TRUE(m_input.active());
   EXPECT_EQ(-1, m_world.showCount);
   EXPECT_EQ(500, m_world.cursor.x);
   EXPECT_EQ(350, m_world.cursor.y);
}

// ShowCursor counts: an unbalanced call would leave the cursor hidden for good.
TEST_F(FreeLookInputTest, CursorVisibilityStaysBalanced)
{
   for (int i {0}; i < 3; ++i) {
      m_input.begin(nullptr);
      m_input.begin(nullptr);
      EXPECT_EQ(-1, m_world.showCount);
      m_input.end();
      m_input.end();
      EXPECT_EQ(0, m_world.showCount);
   }
}

TEST_F(FreeLookInputTest, EndStopsSampling)
{
   beginSettled();
   m_input.end();
   m_world.keysDown = {'W'};

   EXPECT_FALSE(m_input.active());
   expectZero(m_input.poll());
}

// ---------------------------------------------------------------------------------------
// Keys
// ---------------------------------------------------------------------------------------

struct KeyCase
{
   std::set<int> keys;
   float         forward;
   float         strafe;
   float         lift;
};

class MoveKeyTest : public FreeLookInputTest, public testing::WithParamInterface<KeyCase> {};

TEST_P(MoveKeyTest, MapsToAxes)
{
   beginSettled();
   m_world.keysDown = GetParam().keys;
   const FreeLookSample sample {m_input.poll()};

   EXPECT_EQ(GetParam().forward, sample.forward);
   EXPECT_EQ(GetParam().strafe, sample.strafe);
   EXPECT_EQ(GetParam().lift, sample.lift);
}

// Opposite keys cancel out instead of one of them winning.
INSTANTIATE_TEST_CASE_P(Keys, MoveKeyTest, testing::Values(
   KeyCase {{}, 0, 0, 0},
   KeyCase {{'W'}, 1, 0, 0}, KeyCase {{'S'}, -1, 0, 0}, KeyCase {{'W', 'S'}, 0, 0, 0},
   KeyCase {{'D'}, 0, 1, 0}, KeyCase {{'A'}, 0, -1, 0}, KeyCase {{'A', 'D'}, 0, 0, 0},
   KeyCase {{'E'}, 0, 0, 1}, KeyCase {{'Q'}, 0, 0, -1}, KeyCase {{'Q', 'E'}, 0, 0, 0},
   KeyCase {{'W', 'A', 'E'}, 1, -1, 1}, KeyCase {{'X', VK_UP}, 0, 0, 0}), );

TEST_F(FreeLookInputTest, ReportsBoostAndTheHeldButton)
{
   beginSettled();
   m_world.keysDown = {VK_SHIFT};
   EXPECT_TRUE(m_input.poll().boost);
   EXPECT_FALSE(m_input.poll().rightHeld);

   m_world.keysDown = {VK_RBUTTON};
   EXPECT_TRUE(m_input.poll().rightHeld);
   EXPECT_FALSE(m_input.poll().boost);
}

// ---------------------------------------------------------------------------------------
// Look
// ---------------------------------------------------------------------------------------

TEST_F(FreeLookInputTest, ReportsTheMouseOffsetAndRecentres)
{
   beginSettled();
   m_world.cursor = {400 + 12, 300 - 7};
   const FreeLookSample sample {m_input.poll()};

   EXPECT_EQ(12.0f, sample.lookX);
   EXPECT_EQ(-7.0f, sample.lookY);
   EXPECT_EQ(400, m_world.cursor.x);
   EXPECT_EQ(300, m_world.cursor.y);
   EXPECT_EQ(0.0f, m_input.poll().lookX);   // the offset is reported once
}

// Movement between begin() and the first poll must not snap the view.
TEST_F(FreeLookInputTest, FirstSampleOfEverySessionHasNoLookDelta)
{
   for (int session {0}; session < 2; ++session) {
      m_input.begin(nullptr);
      m_world.cursor.x += 200;
      EXPECT_EQ(0.0f, m_input.poll().lookX);
      m_world.cursor.x += 5;
      EXPECT_EQ(5.0f, m_input.poll().lookX);
      m_input.end();
   }
}

// The OS keeps the cursor inside an area that excludes the window centre: a still mouse must
// read as still, not as a constant offset that spins the view forever.
TEST_F(FreeLookInputTest, ClampedWarpDoesNotDrift)
{
   m_world.clip = RECT {0, 0, 100, 100};
   beginSettled();
   for (int i {0}; i < 5; ++i)
      EXPECT_EQ(0.0f, m_input.poll().lookX);

   m_world.cursor.x -= 9;
   EXPECT_EQ(-9.0f, m_input.poll().lookX);
}

TEST_F(FreeLookInputTest, BlockedWarpStillGivesHonestDeltas)
{
   m_world.warpBlocked = true;
   m_world.cursor      = {10, 10};
   beginSettled();

   m_world.cursor.y += 4;
   EXPECT_EQ(4.0f, m_input.poll().lookY);
   EXPECT_EQ(0.0f, m_input.poll().lookY);
}
