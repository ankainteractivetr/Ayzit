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

#include "framework/GUI/Viewport/OFitOrNativeFraming.hpp"
#include "framework/GUI/Viewport/PanBounds.hpp"

using namespace anka::GUI::Viewport;

namespace
{
   constexpr double k_far {1e9};   // any offset beyond every bound, to read a bound back
}

// ---------------------------------------------------------------------------------------
// Extent
// ---------------------------------------------------------------------------------------

TEST(ExtentTest, IsEmptyUnlessBothSidesArePositive)
{
   EXPECT_TRUE(Extent {}.isEmpty());
   EXPECT_TRUE((Extent {0.0, 10.0}.isEmpty()));
   EXPECT_TRUE((Extent {10.0, 0.0}.isEmpty()));
   EXPECT_TRUE((Extent {-1.0, 10.0}.isEmpty()));
   EXPECT_FALSE((Extent {1.0, 1.0}.isEmpty()));
   EXPECT_FALSE((Extent {1e-9, 1e-9}.isEmpty()));
}

// ---------------------------------------------------------------------------------------
// Pan bounds
// ---------------------------------------------------------------------------------------

TEST(PanBoundsTest, ClampsSymmetricallyPerAxis)
{
   const PanBounds bounds {10.0, 5.0};

   EXPECT_EQ(3.0, bounds.clampX(3.0));
   EXPECT_EQ(10.0, bounds.clampX(11.0));
   EXPECT_EQ(-10.0, bounds.clampX(-k_far));
   EXPECT_EQ(5.0, bounds.clampY(5.1));
   EXPECT_EQ(-5.0, bounds.clampY(-6.0));
}

TEST(PanBoundsTest, OneOverflowingAxisAllowsPanning)
{
   EXPECT_FALSE((PanBounds {0.0, 0.0}.allowsPan()));
   EXPECT_TRUE((PanBounds {1.0, 0.0}.allowsPan()));
   EXPECT_TRUE((PanBounds {0.0, 1.0}.allowsPan()));
}

struct BoundsCase
{
   Extent content;
   double scale;
   double rotation;
   Extent viewport;
   double maxX;
   double maxY;
};

class MakePanBoundsTest : public testing::TestWithParam<BoundsCase> {};

TEST_P(MakePanBoundsTest, IsHalfTheOverhangOfTheRotatedImage)
{
   const BoundsCase& c {GetParam()};
   const PanBounds   bounds {makePanBounds(c.content, c.scale, c.rotation, c.viewport)};

   EXPECT_NEAR(c.maxX, bounds.clampX(k_far), 1e-9);
   EXPECT_NEAR(c.maxY, bounds.clampY(k_far), 1e-9);
}

INSTANTIATE_TEST_CASE_P(Cases, MakePanBoundsTest, testing::Values(
   BoundsCase {{100, 100}, 1.0, 0, {200, 200}, 0, 0},
   BoundsCase {{200, 200}, 1.0, 0, {200, 200}, 0, 0},
   BoundsCase {{300, 100}, 1.0, 0, {200, 200}, 50, 0},
   BoundsCase {{300, 100}, 4.0, 0, {200, 200}, 500, 100},
   BoundsCase {{300, 100}, 1.0, 90, {200, 200}, 0, 50},     // the axes swap
   BoundsCase {{300, 100}, 1.0, 180, {200, 200}, 50, 0},
   BoundsCase {{300, 100}, 1.0, 270, {200, 200}, 0, 50},
   BoundsCase {{300, 100}, 1.0, -90, {200, 200}, 0, 50},
   BoundsCase {{0, 0}, 1.0, 0, {200, 200}, 0, 0},
   BoundsCase {{300, 100}, 0.0, 0, {200, 200}, 0, 0},
   BoundsCase {{300, 100}, 1.0, 0, {0, 0}, 150, 50}), );

TEST(PanBoundsTest, ADiagonalRotationUsesTheBoundingBox)
{
   const PanBounds bounds {makePanBounds({100, 100}, 1.0, 45.0, {100, 100})};

   EXPECT_NEAR((100.0 * std::numbers::sqrt2 - 100.0) / 2.0, bounds.clampX(k_far), 1e-9);
}

// ---------------------------------------------------------------------------------------
// Framing
// ---------------------------------------------------------------------------------------

struct FramingCase
{
   Extent content;
   Extent viewport;
   double percent;
};

class FramingTest : public testing::TestWithParam<FramingCase> {};

TEST_P(FramingTest, ShrinksToFitButNeverEnlarges)
{
   EXPECT_DOUBLE_EQ(GetParam().percent, OFitOrNativeFraming {}.zoomPercentFor(GetParam().content, GetParam().viewport));
}

INSTANTIATE_TEST_CASE_P(Cases, FramingTest, testing::Values(
   FramingCase {{100, 100}, {800, 600}, 100},
   FramingCase {{800, 600}, {800, 600}, 100},
   FramingCase {{1600, 600}, {800, 600}, 50},
   FramingCase {{800, 2400}, {800, 600}, 25},
   FramingCase {{1600, 2400}, {800, 600}, 25},
   FramingCase {{80'000, 1}, {800, 600}, 1},
   FramingCase {{0, 0}, {800, 600}, 100},            // nothing opened yet
   FramingCase {{1600, 600}, {0, 0}, 100},           // no layout yet
   FramingCase {{1600, 600}, {-1, 600}, 100}), );
