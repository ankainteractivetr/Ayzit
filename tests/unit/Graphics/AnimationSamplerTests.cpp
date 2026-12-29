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

#include "framework/Graphics/Animation/OAnimationSampler.hpp"

using namespace DirectX;
using namespace anka::Graphics::Animation;
using namespace anka::Graphics::Model;

namespace
{
   XMFLOAT4X4 store(const XMMATRIX& matrix)
   {
      XMFLOAT4X4 result;
      XMStoreFloat4x4(&result, matrix);
      return result;
   }

   XMFLOAT3 apply(const XMFLOAT4X4& matrix, XMFLOAT3 point)
   {
      XMStoreFloat3(&point, XMVector3TransformCoord(XMLoadFloat3(&point), XMLoadFloat4x4(&matrix)));
      return point;
   }

   void expectPoint(XMFLOAT3 expected, XMFLOAT3 actual)
   {
      EXPECT_NEAR(expected.x, actual.x, 1e-4f);
      EXPECT_NEAR(expected.y, actual.y, 1e-4f);
      EXPECT_NEAR(expected.z, actual.z, 1e-4f);
   }

   QuaternionKey turnAboutZ(double time, float degrees)
   {
      QuaternionKey key {time, {}};
      XMStoreFloat4(&key.value, XMQuaternionRotationAxis(XMVectorSet(0, 0, 1, 0), XMConvertToRadians(degrees)));
      return key;
   }

   // root (1,0,0) > child (0,2,0), one bone on the child; the clip runs 10 ticks at 10 ticks/s.
   class AnimationSamplerTest : public testing::Test
   {
      protected:
         void SetUp() override
         {
            m_skeleton.nodes.resize(2);
            m_skeleton.nodes[0].localTransform = store(XMMatrixTranslation(1, 0, 0));
            m_skeleton.nodes[1].localTransform = store(XMMatrixTranslation(0, 2, 0));
            m_skeleton.nodes[1].parent         = 0;
            m_skeleton.bones.push_back({L"bone", 1});
            m_skeleton.animations.push_back({L"clip", std::chrono::milliseconds {1000}, 10.0, 10.0, {AnimationChannel {1}}});
         }

         AnimationChannel& channel(void) { return m_skeleton.animations[0].channels[0]; }

         const SkeletonPose& pose(double seconds, int clip = 0)
         {
            OAnimationSampler {}.pose(m_skeleton, clip, seconds, m_pose);
            return m_pose;
         }

         // Where the child's own origin ends up.
         XMFLOAT3 childAt(double seconds, int clip = 0) { return apply(pose(seconds, clip).nodeGlobals[1], {0, 0, 0}); }

         Skeleton     m_skeleton;
         SkeletonPose m_pose;
   };
}

// ---------------------------------------------------------------------------------------
// Bind pose
// ---------------------------------------------------------------------------------------

TEST_F(AnimationSamplerTest, WithoutAClipTheBindPoseIsUsed)
{
   channel().positions = {{0.0, {50, 50, 50}}};
   for (const int clip : {-1, 1, 99})
      expectPoint({1, 2, 0}, childAt(0.0, clip));

   m_skeleton.animations[0].channels.clear();
   expectPoint({1, 2, 0}, childAt(0.5));
}

TEST_F(AnimationSamplerTest, AnEmptySkeletonGivesAnEmptyPose)
{
   m_pose.nodeGlobals.resize(7);   // a reused pose must shrink
   m_pose.bonePalette.resize(7);
   OAnimationSampler {}.pose(Skeleton {}, 0, 0.0, m_pose);

   EXPECT_TRUE(m_pose.nodeGlobals.empty());
   EXPECT_TRUE(m_pose.bonePalette.empty());
}

// ---------------------------------------------------------------------------------------
// Tracks
// ---------------------------------------------------------------------------------------

TEST_F(AnimationSamplerTest, PositionsAreInterpolatedLinearly)
{
   channel().positions = {{0.0, {0, 0, 0}}, {4.0, {8, 0, 0}}, {10.0, {8, 6, 0}}};

   expectPoint({1, 0, 0}, childAt(0.0));
   expectPoint({5, 0, 0}, childAt(0.2));
   expectPoint({9, 0, 0}, childAt(0.4));
   expectPoint({9, 3, 0}, childAt(0.7));
}

TEST_F(AnimationSamplerTest, TimesOutsideTheKeysHoldTheEnds)
{
   channel().positions = {{3.0, {1, 0, 0}}, {6.0, {5, 0, 0}}};

   expectPoint({2, 0, 0}, childAt(0.1));
   expectPoint({6, 0, 0}, childAt(0.9));
}

TEST_F(AnimationSamplerTest, RotationsAreInterpolatedOnTheSphere)
{
   channel().rotations = {turnAboutZ(0.0, 0.0f), turnAboutZ(10.0, 90.0f)};
   const float half {std::cos(XM_PIDIV4)};
   const XMFLOAT3 tip {apply(pose(0.5).nodeGlobals[1], {1, 0, 0})};

   expectPoint({1 + half, 2 + half, 0}, tip);   // unit length: a lerped matrix would shrink it
}

TEST_F(AnimationSamplerTest, ScalesAreInterpolated)
{
   channel().scales = {{0.0, {1, 1, 1}}, {10.0, {3, 1, 1}}};

   expectPoint({3, 2, 0}, apply(pose(0.5).nodeGlobals[1], {1, 0, 0}));
}

// A clip that keys only the rotation must leave the bind offset and scale in place.
TEST_F(AnimationSamplerTest, UnkeyedTracksKeepTheBindValue)
{
   m_skeleton.nodes[1].localTransform = store(XMMatrixScaling(2, 2, 2) * XMMatrixTranslation(0, 2, 0));
   channel().rotations = {turnAboutZ(0.0, 90.0f)};

   expectPoint({1, 4, 0}, apply(pose(0.0).nodeGlobals[1], {1, 0, 0}));
}

TEST_F(AnimationSamplerTest, ScaleRotationTranslationApplyInThatOrder)
{
   channel().positions = {{0.0, {0, 0, 5}}};
   channel().rotations = {turnAboutZ(0.0, 90.0f)};
   channel().scales    = {{0.0, {2, 1, 1}}};

   expectPoint({1, 2, 5}, apply(pose(0.0).nodeGlobals[1], {1, 0, 0}));
}

// Exporters hide parts with a zero scale. A partial channel must not blow them up again.
TEST_F(AnimationSamplerTest, AZeroBindScaleStaysZero)
{
   m_skeleton.nodes[1].localTransform = store(XMMatrixScaling(0, 0, 0));
   channel().positions = {{0.0, {1, 1, 1}}};

   expectPoint({2, 1, 1}, apply(pose(0.0).nodeGlobals[1], {1, 0, 0}));
}

TEST_F(AnimationSamplerTest, CoincidentKeysDoNotDivideByZero)
{
   channel().positions = {{0.0, {0, 0, 0}}, {5.0, {1, 0, 0}}, {5.0, {7, 0, 0}}, {10.0, {7, 0, 0}}};

   expectPoint({8, 0, 0}, childAt(0.5));
}

// ---------------------------------------------------------------------------------------
// Time
// ---------------------------------------------------------------------------------------

TEST_F(AnimationSamplerTest, PlaybackLoops)
{
   channel().positions = {{0.0, {0, 0, 0}}, {10.0, {10, 0, 0}}};

   expectPoint({3.5f, 0, 0}, childAt(0.25));
   expectPoint({3.5f, 0, 0}, childAt(1.25));
   expectPoint({3.5f, 0, 0}, childAt(100.25));
   expectPoint({1, 0, 0}, childAt(1.0));    // the end is the start of the next round
   expectPoint({8.5f, 0, 0}, childAt(-0.25));
}

TEST_F(AnimationSamplerTest, AClipWithoutLengthShowsItsFirstFrame)
{
   m_skeleton.animations[0].durationTicks = 0.0;
   channel().positions = {{0.0, {4, 0, 0}}, {10.0, {9, 0, 0}}};

   expectPoint({5, 0, 0}, childAt(3.0));
}

// ---------------------------------------------------------------------------------------
// Hierarchy and palette
// ---------------------------------------------------------------------------------------

TEST_F(AnimationSamplerTest, AParentsMotionCarriesItsChildren)
{
   channel().node      = 0;
   channel().rotations = {turnAboutZ(0.0, 90.0f)};

   expectPoint({-1, 0, 0}, childAt(0.0));
}

TEST_F(AnimationSamplerTest, ChannelsForUnknownNodesAreIgnored)
{
   for (const int node : {-1, 2, 1'000}) {
      channel().node      = node;
      channel().positions = {{0.0, {50, 0, 0}}};
      expectPoint({1, 2, 0}, childAt(0.0));
   }
}

// offset * world: at the bind pose a vertex must come out where it went in.
TEST_F(AnimationSamplerTest, TheBindPosePaletteIsTheIdentity)
{
   m_skeleton.bones[0].offset = store(XMMatrixTranslation(-1, -2, 0));

   expectPoint({7, 8, 9}, apply(pose(0.0, -1).bonePalette[0], {7, 8, 9}));
}

TEST_F(AnimationSamplerTest, ThePaletteFollowsTheAnimatedNode)
{
   m_skeleton.bones[0].offset = store(XMMatrixTranslation(-1, -2, 0));
   channel().positions        = {{0.0, {0, 5, 0}}};

   expectPoint({0, 3, 0}, apply(pose(0.0).bonePalette[0], {0, 0, 0}));
}

TEST_F(AnimationSamplerTest, AnUnplacedBoneLeavesItsVerticesAlone)
{
   for (const int node : {ModelBone::k_noNode, 2}) {
      m_skeleton.bones[0].node = node;
      EXPECT_TRUE(XMMatrixIsIdentity(XMLoadFloat4x4(&pose(0.0).bonePalette[0])));
   }
}

// ---------------------------------------------------------------------------------------
// Skeleton
// ---------------------------------------------------------------------------------------

TEST(SkeletonTest, IsLiftedOutOfAModel)
{
   Model model;
   model.nodes.resize(3);
   model.bones.resize(2);
   model.animations.resize(1);
   model.globalInverseTransform._41 = 7.0f;
   const Skeleton skeleton {buildSkeleton(model)};

   EXPECT_TRUE(skeleton.hasAnimation());
   EXPECT_EQ(3u, skeleton.nodes.size());
   EXPECT_EQ(2u, skeleton.bones.size());
   EXPECT_EQ(7.0f, skeleton.globalInverse._41);
}

TEST(SkeletonTest, WithoutClipsThereIsNoAnimation)
{
   Model model;
   model.bones.resize(2);

   EXPECT_FALSE(buildSkeleton(model).hasAnimation());
   EXPECT_FALSE(Skeleton {}.hasAnimation());
}
