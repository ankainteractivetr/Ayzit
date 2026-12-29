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

#include "framework/Graphics/ModelConversion/OAnimationRetimer.hpp"
#include "framework/Graphics/ModelConversion/OChannelKeyAligner.hpp"
#include "framework/Graphics/ModelConversion/ORotationKeyRefiner.hpp"
#include "support/AnimatedScene.hpp"

using namespace anka::Graphics::ModelConversion;
using ayzit::Tests::AnimatedScene;

namespace
{
   constexpr float k_pi {3.14159265f};

   aiQuatKey turn(double time, const aiVector3D& axis, float degrees)
   {
      return {time, aiQuaternion {axis, degrees * k_pi / 180.0f}};
   }

   aiQuatKey turnAboutZ(double time, float degrees) { return turn(time, {0, 0, 1}, degrees); }

   std::vector<double> times(const aiQuatKey* keys, unsigned int count)
   {
      std::vector<double> result;
      for (unsigned int i {0}; i < count; ++i)
         result.push_back(keys[i].mTime);
      return result;
   }

   std::vector<double> rotationTimes(const AnimatedScene& scene)
   {
      return times(scene.channel().mRotationKeys, scene.channel().mNumRotationKeys);
   }

   // The angle between two rotations; q and -q are the same rotation.
   float angleBetween(const aiQuaternion& a, const aiQuaternion& b)
   {
      const float dot {std::abs(a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z)};
      return 2.0f * std::acos((std::min)(1.0f, dot)) * 180.0f / k_pi;
   }

   using Times = std::vector<double>;
}

// ---------------------------------------------------------------------------------------
// Retimer
// ---------------------------------------------------------------------------------------

struct RateCase
{
   double ticksPerSecond;
   double divisor;
};

class RetimerTest : public testing::TestWithParam<RateCase>
{
   protected:
      void SetUp() override
      {
         m_scene.positions = {{0.0, {1, 2, 3}}, {50.0, {4, 5, 6}}};
         m_scene.rotations = {turnAboutZ(25.0, 0.0f)};
         m_scene.scales    = {{100.0, {1, 1, 1}}};
         m_scene.animation().mDuration = 100.0;
      }

      AnimatedScene m_scene;
};

TEST_P(RetimerTest, RescalesEveryTrackToSeconds)
{
   m_scene.animation().mTicksPerSecond = GetParam().ticksPerSecond;
   OAnimationRetimer {}.retimeToSeconds(m_scene.install(), L"source.fbx");

   EXPECT_DOUBLE_EQ(1.0, m_scene.animation().mTicksPerSecond);
   EXPECT_DOUBLE_EQ(100.0 / GetParam().divisor, m_scene.animation().mDuration);
   EXPECT_DOUBLE_EQ(0.0, m_scene.positions[0].mTime);
   EXPECT_DOUBLE_EQ(50.0 / GetParam().divisor, m_scene.positions[1].mTime);
   EXPECT_DOUBLE_EQ(25.0 / GetParam().divisor, m_scene.rotations[0].mTime);
   EXPECT_DOUBLE_EQ(100.0 / GetParam().divisor, m_scene.scales[0].mTime);
   EXPECT_EQ(5.0f, m_scene.positions[1].mValue.y);   // values are none of its business
}

// A missing rate means 25, the same fallback the viewer plays with.
INSTANTIATE_TEST_CASE_P(Rates, RetimerTest, testing::Values(
   RateCase {1.0, 1.0}, RateCase {30.0, 30.0}, RateCase {1000.0, 1000.0}, RateCase {0.5, 0.5}, RateCase {0.0, 25.0}, RateCase {-1.0, 25.0}), );

// The export of a file without a rate must run as fast as the viewport played it.
TEST(AnimationRetimerTest, AMissingRateMeansTheDefaultOfTheSourceFormat)
{
   AnimatedScene scene;
   scene.positions             = {{9600.0, {}}};
   scene.animation().mDuration = 9600.0;
   OAnimationRetimer {}.retimeToSeconds(scene.install(), L"walk.x");

   EXPECT_DOUBLE_EQ(2.0, scene.animation().mDuration);
   EXPECT_DOUBLE_EQ(2.0, scene.positions[0].mTime);
}

TEST(AnimationRetimerTest, RetimingTwiceChangesNothingMore)
{
   AnimatedScene scene;
   scene.positions                   = {{60.0, {}}};
   scene.animation().mDuration       = 60.0;
   scene.animation().mTicksPerSecond = 30.0;
   OAnimationRetimer {}.retimeToSeconds(scene.install(), L"source.fbx");
   OAnimationRetimer {}.retimeToSeconds(scene.install(), L"source.fbx");

   EXPECT_DOUBLE_EQ(2.0, scene.positions[0].mTime);
   EXPECT_DOUBLE_EQ(2.0, scene.animation().mDuration);
}

TEST(AnimationRetimerTest, ASceneWithoutAnimationsIsFine)
{
   aiScene scene;

   EXPECT_NO_THROW(OAnimationRetimer {}.retimeToSeconds(scene, L"source.fbx"));
}

// ---------------------------------------------------------------------------------------
// Key aligner
// ---------------------------------------------------------------------------------------

class ChannelKeyAlignerTest : public testing::Test
{
   protected:
      const aiNodeAnim& align(void)
      {
         m_aligner = std::make_unique<OChannelKeyAligner>();
         m_aligner->alignChannels(m_scene.install());
         return m_scene.channel();
      }

      AnimatedScene                       m_scene;
      std::unique_ptr<OChannelKeyAligner> m_aligner;
};

TEST_F(ChannelKeyAlignerTest, ResamplesOntoTheUnionOfAllKeyTimes)
{
   m_scene.positions = {{0.0, {0, 0, 0}}, {4.0, {4, 0, 0}}};
   m_scene.rotations = {turnAboutZ(0.0, 0.0f), turnAboutZ(1.0, 10.0f), turnAboutZ(2.0, 20.0f)};
   m_scene.scales    = {{0.0, {1, 1, 1}}};
   const aiNodeAnim& channel {align()};

   EXPECT_EQ((Times {0.0, 1.0, 2.0, 4.0}), rotationTimes(m_scene));
   EXPECT_EQ(4u, channel.mNumPositionKeys);
   EXPECT_EQ(4u, channel.mNumScalingKeys);
}

TEST_F(ChannelKeyAlignerTest, InterpolatesBetweenAndHoldsOutsideTheKeys)
{
   m_scene.positions = {{1.0, {10, 0, 0}}, {3.0, {30, 0, 0}}};
   m_scene.rotations = {turnAboutZ(0.0, 0.0f), turnAboutZ(2.0, 90.0f), turnAboutZ(5.0, 90.0f)};
   m_scene.scales    = {{0.0, {2, 2, 2}}};
   const aiNodeAnim& channel {align()};   // times 0 1 2 3 5

   EXPECT_FLOAT_EQ(10.0f, channel.mPositionKeys[0].mValue.x);   // before the first key
   EXPECT_FLOAT_EQ(20.0f, channel.mPositionKeys[2].mValue.x);
   EXPECT_FLOAT_EQ(30.0f, channel.mPositionKeys[4].mValue.x);   // after the last key
   EXPECT_NEAR(45.0f, angleBetween(channel.mRotationKeys[0].mValue, channel.mRotationKeys[1].mValue), 0.01f);
   EXPECT_FLOAT_EQ(2.0f, channel.mScalingKeys[4].mValue.z);
}

TEST_F(ChannelKeyAlignerTest, AMissingTrackTakesTheNodesRestValue)
{
   m_scene.root().mTransformation = aiMatrix4x4 {aiVector3D {2, 3, 4}, aiQuaternion {}, aiVector3D {7, 8, 9}};
   m_scene.rotations              = {turnAboutZ(0.0, 0.0f), turnAboutZ(1.0, 10.0f)};
   const aiNodeAnim& channel {align()};

   ASSERT_EQ(2u, channel.mNumPositionKeys);
   EXPECT_FLOAT_EQ(8.0f, channel.mPositionKeys[1].mValue.y);
   EXPECT_FLOAT_EQ(4.0f, channel.mScalingKeys[1].mValue.z);
}

TEST_F(ChannelKeyAlignerTest, AnUnknownNodeRestsAtTheIdentity)
{
   m_scene.root().mName = "SomethingElse";
   m_scene.rotations    = {turnAboutZ(0.0, 0.0f)};
   const aiNodeAnim& channel {align()};

   EXPECT_FLOAT_EQ(0.0f, channel.mPositionKeys[0].mValue.x);
   EXPECT_FLOAT_EQ(1.0f, channel.mScalingKeys[0].mValue.x);
}

TEST_F(ChannelKeyAlignerTest, AlignedAndEmptyChannelsAreNotTouched)
{
   align();
   EXPECT_EQ(0u, m_scene.channel().mNumPositionKeys);

   m_scene.positions = {{0.0, {}}, {1.0, {}}};
   m_scene.rotations = {turnAboutZ(0.0, 0.0f), turnAboutZ(1.0, 0.0f)};
   m_scene.scales    = {{0.0, {1, 1, 1}}, {1.0, {1, 1, 1}}};
   align();
   EXPECT_EQ(m_scene.positions.data(), m_scene.channel().mPositionKeys);
   EXPECT_EQ(m_scene.rotations.data(), m_scene.channel().mRotationKeys);
}

// Equal counts are not enough: the same number of keys at other times is still misaligned.
TEST_F(ChannelKeyAlignerTest, EqualCountsAtDifferentTimesAreAligned)
{
   m_scene.positions = {{0.0, {}}, {1.0, {}}};
   m_scene.rotations = {turnAboutZ(0.0, 0.0f), turnAboutZ(2.0, 0.0f)};
   m_scene.scales    = {{0.0, {1, 1, 1}}, {1.0, {1, 1, 1}}};
   align();

   EXPECT_EQ((Times {0.0, 1.0, 2.0}), rotationTimes(m_scene));
}

// The scene frees its arrays inside the Assimp DLL: it must get back exactly its own.
TEST_F(ChannelKeyAlignerTest, DestructionRestoresTheOriginalArrays)
{
   m_scene.positions = {{0.0, {}}};
   m_scene.rotations = {turnAboutZ(0.0, 0.0f), turnAboutZ(1.0, 10.0f)};
   align();
   ASSERT_NE(m_scene.positions.data(), m_scene.channel().mPositionKeys);
   m_aligner.reset();

   EXPECT_EQ(m_scene.positions.data(), m_scene.channel().mPositionKeys);
   EXPECT_EQ(1u, m_scene.channel().mNumPositionKeys);
   EXPECT_EQ(2u, m_scene.channel().mNumRotationKeys);
   EXPECT_EQ(nullptr, m_scene.channel().mScalingKeys);
   EXPECT_EQ(0u, m_scene.channel().mNumScalingKeys);
}

// ---------------------------------------------------------------------------------------
// Rotation refiner
// ---------------------------------------------------------------------------------------

class RotationKeyRefinerTest : public testing::Test
{
   protected:
      const aiNodeAnim& refine(void)
      {
         m_refiner = std::make_unique<ORotationKeyRefiner>();
         m_refiner->refineForEulerExport(m_scene.install());
         return m_scene.channel();
      }

      AnimatedScene                        m_scene;
      std::unique_ptr<ORotationKeyRefiner> m_refiner;
};

TEST_F(RotationKeyRefinerTest, SmoothMotionIsLeftAlone)
{
   m_scene.rotations = {turnAboutZ(0.0, 0.0f), turnAboutZ(1.0, 40.0f), turnAboutZ(2.0, 80.0f)};
   refine();

   EXPECT_EQ(m_scene.rotations.data(), m_scene.channel().mRotationKeys);
}

TEST_F(RotationKeyRefinerTest, ZeroOrOneKeyIsLeftAlone)
{
   refine();
   EXPECT_EQ(0u, m_scene.channel().mNumRotationKeys);
   m_scene.rotations = {turnAboutZ(0.0, 170.0f)};
   refine();
   EXPECT_EQ(1u, m_scene.channel().mNumRotationKeys);
}

// 170 to 190 degrees is a small motion, but as Euler angles it reads 170 to -170.
TEST_F(RotationKeyRefinerTest, ABranchFlipIsConfinedToASliver)
{
   m_scene.rotations = {turnAboutZ(0.0, 170.0f), turnAboutZ(1.0, 190.0f)};
   const Times refined {(refine(), rotationTimes(m_scene))};

   ASSERT_GT(refined.size(), 2u);
   EXPECT_EQ(0.0, refined.front());
   EXPECT_EQ(1.0, refined.back());
   double smallest {1.0};
   for (std::size_t i {1}; i < refined.size(); ++i)
      smallest = (std::min)(smallest, refined[i] - refined[i - 1]);
   EXPECT_GT(smallest, 0.0);   // strictly increasing
   EXPECT_LE(smallest, 0.0002);
}

TEST_F(RotationKeyRefinerTest, InsertedKeysLieOnTheOriginalMotion)
{
   m_scene.rotations = {turnAboutZ(0.0, 170.0f), turnAboutZ(1.0, 190.0f)};
   const aiNodeAnim& channel {refine()};
   for (unsigned int i {0}; i < channel.mNumRotationKeys; ++i) {
      const aiQuatKey& key {channel.mRotationKeys[i]};
      EXPECT_NEAR(0.0f, angleBetween(turnAboutZ(0.0, 170.0f + 20.0f * static_cast<float>(key.mTime)).mValue, key.mValue), 0.1f);
   }
}

TEST_F(RotationKeyRefinerTest, OnlyTheUnsafeSegmentIsSplit)
{
   m_scene.rotations = {turnAboutZ(0.0, 100.0f), turnAboutZ(1.0, 170.0f), turnAboutZ(2.0, 190.0f), turnAboutZ(3.0, 250.0f)};
   const Times refined {(refine(), rotationTimes(m_scene))};

   for (const double time : refined)
      EXPECT_TRUE(time == 0.0 || time == 3.0 || (time >= 1.0 && time <= 2.0)) << time;
}

TEST_F(RotationKeyRefinerTest, SegmentsBelowTheTimeFloorAreNotSplit)
{
   m_scene.rotations = {turnAboutZ(0.0, 170.0f), turnAboutZ(0.0001, 190.0f)};

   EXPECT_EQ(2u, refine().mNumRotationKeys);
}

// Corrupt files: the recursion has to end.
TEST_F(RotationKeyRefinerTest, BrokenKeyTimesTerminate)
{
   for (const double end : {0.0, -1.0, HUGE_VAL, std::nan(""), 1e300}) {
      m_scene.rotations = {turnAboutZ(0.0, 170.0f), turnAboutZ(end, 190.0f)};
      EXPECT_GE(refine().mNumRotationKeys, 2u);
      m_refiner.reset();
   }
}

TEST_F(RotationKeyRefinerTest, DestructionRestoresTheOriginalArray)
{
   m_scene.rotations = {turnAboutZ(0.0, 170.0f), turnAboutZ(1.0, 190.0f)};
   refine();
   ASSERT_NE(m_scene.rotations.data(), m_scene.channel().mRotationKeys);
   m_refiner.reset();

   EXPECT_EQ(m_scene.rotations.data(), m_scene.channel().mRotationKeys);
   EXPECT_EQ(2u, m_scene.channel().mNumRotationKeys);
}
