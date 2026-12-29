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

#include "framework/Graphics/Model/AnimationTickRate.hpp"

using namespace anka::Graphics::Model;

TEST(AnimationTickRateTest, FormatsWithADefaultUseIt)
{
   EXPECT_EQ(4800.0, defaultTicksPerSecond(L"C:\\models\\walk.x"));
   EXPECT_EQ(60.0, defaultTicksPerSecond(L"walk.b3d"));
   EXPECT_EQ(30.0, defaultTicksPerSecond(L"walk.3ds"));
   EXPECT_EQ(30.0, defaultTicksPerSecond(L"walk.prj"));
}

TEST(AnimationTickRateTest, EveryOtherFormatFallsBackTo25)
{
   for (const wchar_t* path : {L"walk.fbx", L"walk.dae", L"walk", L"", L"walk.x.fbx", L"C:\\dir.x\\walk"})
      EXPECT_EQ(25.0, defaultTicksPerSecond(path)) << path;
}

TEST(AnimationTickRateTest, TheExtensionIsCaseInsensitive)
{
   EXPECT_EQ(4800.0, defaultTicksPerSecond(L"WALK.X"));
   EXPECT_EQ(60.0, defaultTicksPerSecond(L"walk.B3D"));
}

// What the file says always wins over what its format would assume.
TEST(AnimationTickRateTest, AStatedRateIsKept)
{
   for (const double stated : {0.5, 24.0, 1000.0, 46'186'158'000.0})
      EXPECT_EQ(stated, resolveTicksPerSecond(stated, L"walk.x"));
}

TEST(AnimationTickRateTest, AnUnusableRateMeansTheDefault)
{
   for (const double stated : {0.0, -30.0, std::nan(""), HUGE_VAL, -HUGE_VAL}) {
      EXPECT_EQ(4800.0, resolveTicksPerSecond(stated, L"walk.x"));
      EXPECT_EQ(25.0, resolveTicksPerSecond(stated, L"walk.fbx"));
   }
}
