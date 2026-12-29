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

#include "framework/Graphics/Camera/OFlyCamera.hpp"
#include "framework/Graphics/Camera/OOrbitCamera.hpp"
#include "framework/Graphics/Camera/PerspectiveLens.hpp"

#include <numbers>

using namespace DirectX;
using namespace anka::Graphics::Camera;

namespace
{
   constexpr float k_epsilon {1e-3f};

   void expectNear(const XMFLOAT3& expected, const XMFLOAT3& actual, float tolerance = k_epsilon)
   {
      EXPECT_NEAR(expected.x, actual.x, tolerance);
      EXPECT_NEAR(expected.y, actual.y, tolerance);
      EXPECT_NEAR(expected.z, actual.z, tolerance);
   }

   float distance(const XMFLOAT3& a, const XMFLOAT3& b)
   {
      return XMVectorGetX(XMVector3Length(XMVectorSubtract(XMLoadFloat3(&a), XMLoadFloat3(&b))));
   }

   // Where a world point lands in normalized device coordinates.
   XMFLOAT3 project(const ICamera& camera, const XMFLOAT3& point)
   {
      XMFLOAT3 result;
      XMStoreFloat3(&result, XMVector3TransformCoord(XMLoadFloat3(&point), XMMatrixMultiply(camera.view(), camera.projection())));
      return result;
   }

   bool onScreen(const XMFLOAT3& ndc)
   {
      return std::abs(ndc.x) <= 1.0f && std::abs(ndc.y) <= 1.0f && ndc.z >= 0.0f && ndc.z <= 1.0f;
   }

   constexpr float k_framing {3.397f};   // 1.3 / sin(fov / 2): eye distance per radius
}

// ---------------------------------------------------------------------------------------
// Orbit: framing
// ---------------------------------------------------------------------------------------

struct FrameCase
{
   XMFLOAT3 center;
   float    radius;
};

class OrbitFrameTest : public testing::TestWithParam<FrameCase> {};

TEST_P(OrbitFrameTest, CentresTheModelAndFitsItsSphere)
{
   const auto [center, radius] = GetParam();
   OOrbitCamera camera;
   camera.setViewport(800, 600);
   camera.frame(center, radius);

   expectNear({0, 0, project(camera, center).z}, project(camera, center));
   EXPECT_NEAR(k_framing, distance(camera.position(), center) / radius, 0.01f);
   for (const XMFLOAT3 axis : {XMFLOAT3 {1, 0, 0}, XMFLOAT3 {0, 1, 0}, XMFLOAT3 {0, 0, 1}, XMFLOAT3 {-1, 0, 0}, XMFLOAT3 {0, -1, 0}, XMFLOAT3 {0, 0, -1}})
      EXPECT_TRUE(onScreen(project(camera, {center.x + axis.x * radius, center.y + axis.y * radius, center.z + axis.z * radius})));
}

INSTANTIATE_TEST_CASE_P(Models, OrbitFrameTest, testing::Values(
   FrameCase {{0, 0, 0}, 1.0f}, FrameCase {{10, -20, 30}, 5.0f}, FrameCase {{0, 0, 0}, 0.01f}, FrameCase {{0, 0, 0}, 50'000.0f}), );

TEST(OrbitCameraTest, OpensFromTheFarSideSlightlyAbove)
{
   OOrbitCamera camera;
   camera.frame({0, 0, 0}, 1.0f);

   EXPECT_LT(camera.position().z, 0.0f);
   EXPECT_NEAR(0.0f, camera.position().x, k_epsilon);
   EXPECT_NEAR(std::sin(0.35f) * k_framing, camera.position().y, 0.01f);
}

// A single point or an empty box has no extent; the projection must stay valid all the same.
TEST(OrbitCameraTest, DegenerateRadiiStayUsable)
{
   for (const float radius : {0.0f, -5.0f, 1e-20f}) {
      OOrbitCamera camera;
      camera.frame({1, 2, 3}, radius);
      const XMFLOAT3 ndc {project(camera, {1, 2, 3})};
      EXPECT_TRUE(onScreen(ndc)) << radius;
      EXPECT_GT(distance(camera.position(), {1, 2, 3}), 0.0f);
   }
}

TEST(OrbitCameraTest, FramingForgetsThePreviousView)
{
   OOrbitCamera camera;
   camera.frame({0, 0, 0}, 1.0f);
   const XMFLOAT3 fresh {camera.position()};
   camera.setStandardView(StandardView::Top);
   camera.dolly(3.0f);
   camera.frame({0, 0, 0}, 1.0f);

   expectNear(fresh, camera.position());
}

// ---------------------------------------------------------------------------------------
// Orbit: steering
// ---------------------------------------------------------------------------------------

TEST(OrbitCameraTest, OrbitingKeepsTheDistanceAndTheTarget)
{
   OOrbitCamera camera;
   camera.frame({5, 6, 7}, 2.0f);
   const float before {distance(camera.position(), {5, 6, 7})};
   for (int i {0}; i < 20; ++i) {
      camera.orbit(0.7f, 0.3f);
      EXPECT_NEAR(before, distance(camera.position(), {5, 6, 7}), 1e-3f);
      EXPECT_NEAR(0.0f, project(camera, {5, 6, 7}).x, k_epsilon);
   }
}

TEST(OrbitCameraTest, AFullTurnComesBack)
{
   OOrbitCamera camera;
   camera.frame({0, 0, 0}, 1.0f);
   const XMFLOAT3 before {camera.position()};
   camera.orbit(XM_2PI, 0.0f);

   expectNear(before, camera.position());
}

// Beyond this pitch the up vector would switch and the picture would roll during a drag.
TEST(OrbitCameraTest, PitchStopsShortOfThePoles)
{
   for (const float push : {100.0f, -100.0f}) {
      OOrbitCamera camera;
      camera.frame({0, 0, 0}, 1.0f);
      camera.orbit(0.0f, push);
      EXPECT_NEAR(std::copysign(std::sin(1.39626f), -push), camera.forward().y, 1e-4f);
   }
}

TEST(OrbitCameraTest, DollyScalesTheDistanceWithinLimits)
{
   OOrbitCamera camera;
   camera.frame({0, 0, 0}, 2.0f);
   const float before {distance(camera.position(), {})};
   camera.dolly(0.5f);
   EXPECT_NEAR(before * 0.5f, distance(camera.position(), {}), 1e-3f);
   camera.dolly(0.0f);
   EXPECT_NEAR(0.1f, distance(camera.position(), {}), 1e-4f);
   camera.dolly(1e9f);
   EXPECT_NEAR(80.0f, distance(camera.position(), {}), 1e-2f);
}

TEST(OrbitCameraTest, ForwardPointsFromTheEyeToTheTarget)
{
   OOrbitCamera camera;
   camera.frame({1, 2, 3}, 2.0f);
   camera.orbit(0.4f, -0.2f);
   const XMFLOAT3 eye {camera.position()};
   const XMFLOAT3 look {camera.forward()};
   const float    reach {distance(eye, {1, 2, 3})};

   expectNear({1, 2, 3}, {eye.x + look.x * reach, eye.y + look.y * reach, eye.z + look.z * reach});
}

// ---------------------------------------------------------------------------------------
// Orbit: standard views
// ---------------------------------------------------------------------------------------

struct ViewCase
{
   StandardView view;
   XMFLOAT3     eyeSide;
};

class StandardViewTest : public testing::TestWithParam<ViewCase> {};

TEST_P(StandardViewTest, LooksStraightDownItsAxis)
{
   OOrbitCamera camera;
   camera.frame({1, 2, 3}, 2.0f);
   camera.setStandardView(GetParam().view);

   const XMFLOAT3 side {GetParam().eyeSide};
   expectNear({-side.x, -side.y, -side.z}, camera.forward());
   EXPECT_FALSE(XMMatrixIsNaN(camera.view()));
}

// Without perspective a point keeps its place on screen whatever its depth.
TEST_P(StandardViewTest, IsOrthographic)
{
   OOrbitCamera camera;
   camera.frame({0, 0, 0}, 2.0f);
   camera.setStandardView(GetParam().view);
   const XMFLOAT3 look {camera.forward()};
   const XMFLOAT3 nearer {project(camera, {0.5f - look.x, 0.5f - look.y, 0.5f - look.z})};
   const XMFLOAT3 farther {project(camera, {0.5f + look.x, 0.5f + look.y, 0.5f + look.z})};

   EXPECT_NEAR(nearer.x, farther.x, k_epsilon);
   EXPECT_NEAR(nearer.y, farther.y, k_epsilon);
   EXPECT_LT(nearer.z, farther.z);
}

INSTANTIATE_TEST_CASE_P(Views, StandardViewTest, testing::Values(
   ViewCase {StandardView::Top, {0, 1, 0}}, ViewCase {StandardView::Bottom, {0, -1, 0}},
   ViewCase {StandardView::Front, {0, 0, 1}}, ViewCase {StandardView::Back, {0, 0, -1}},
   ViewCase {StandardView::Left, {-1, 0, 0}}, ViewCase {StandardView::Right, {1, 0, 0}}), );

TEST(OrbitCameraTest, ThePerspectivePresetEqualsAFreshFrame)
{
   OOrbitCamera camera;
   camera.frame({0, 0, 0}, 1.0f);
   const XMFLOAT3 fresh {camera.position()};
   camera.orbit(1.0f, 0.2f);
   camera.setStandardView(StandardView::Perspective);

   expectNear(fresh, camera.position());
}

TEST(OrbitCameraTest, DollyZoomsAnOrthographicView)
{
   OOrbitCamera camera;
   camera.frame({0, 0, 0}, 1.0f);
   camera.setStandardView(StandardView::Front);
   const float before {std::abs(project(camera, {0.5f, 0, 0}).x)};
   camera.dolly(0.5f);

   EXPECT_NEAR(before * 2.0f, std::abs(project(camera, {0.5f, 0, 0}).x), k_epsilon);
}

TEST(OrbitCameraTest, OrbitingLeavesTheOrthographicView)
{
   OOrbitCamera camera;
   camera.frame({0, 0, 0}, 1.0f);
   camera.setStandardView(StandardView::Front);
   camera.orbit(0.0f, 0.0f);
   const float nearer {project(camera, {0.5f, 0, 1.0f}).x};
   const float farther {project(camera, {0.5f, 0, -1.0f}).x};

   EXPECT_GT(std::abs(nearer), std::abs(farther));
}

// A portrait window is narrower than the model's sphere at the usual height.
TEST(OrbitCameraTest, OrthographicViewsFitAPortraitWindow)
{
   OOrbitCamera camera;
   camera.setViewport(300, 900);
   camera.frame({0, 0, 0}, 1.0f);
   camera.setStandardView(StandardView::Front);

   EXPECT_TRUE(onScreen(project(camera, {1, 0, 0})));
   EXPECT_TRUE(onScreen(project(camera, {0, 1, 0})));
}

TEST(OrbitCameraTest, PerspectiveFitsEveryWindowShape)
{
   for (const auto& [width, height] : {std::pair {300u, 900u}, std::pair {900u, 300u}, std::pair {500u, 500u}, std::pair {10u, 2'000u}}) {
      OOrbitCamera camera;
      camera.setViewport(width, height);
      camera.frame({0, 0, 0}, 1.0f);
      for (const XMFLOAT3& edge : {XMFLOAT3 {1, 0, 0}, XMFLOAT3 {-1, 0, 0}, XMFLOAT3 {0, 1, 0}, XMFLOAT3 {0, -1, 0}})
         EXPECT_TRUE(onScreen(project(camera, edge))) << width << "x" << height;
   }
}

// The window may turn portrait after the model was framed; nobody frames it again then.
TEST(OrbitCameraTest, PerspectiveStillFitsAfterNarrowingTheWindow)
{
   OOrbitCamera camera;
   camera.setViewport(1'600, 900);
   camera.frame({0, 0, 0}, 1.0f);
   camera.setViewport(300, 900);

   EXPECT_TRUE(onScreen(project(camera, {1, 0, 0})));
   EXPECT_TRUE(onScreen(project(camera, {-1, 0, 0})));
}

// Entering free flight must not make the model jump, whatever the shape of the window.
TEST(PerspectiveLensTest, BothCamerasShareIt)
{
   for (const std::uint32_t width : {300u, 900u, 1'600u}) {
      OOrbitCamera orbit;
      OFlyCamera   fly;
      orbit.setViewport(width, 900);
      fly.setViewport(width, 900);
      orbit.frame({0, 0, 0}, 1.0f);
      fly.place(orbit.position(), orbit.forward(), 1.0f, {0, 0, 0});
      EXPECT_NEAR(project(orbit, {1, 0, 0}).x, project(fly, {1, 0, 0}).x, 1e-3f) << width;
   }
}

TEST(PerspectiveLensTest, OnlyPortraitWidensTheVerticalView)
{
   EXPECT_FLOAT_EQ(PerspectiveLens::k_fov, PerspectiveLens::verticalFov(1.0f));
   EXPECT_FLOAT_EQ(PerspectiveLens::k_fov, PerspectiveLens::verticalFov(3.0f));
   EXPECT_GT(PerspectiveLens::verticalFov(0.5f), PerspectiveLens::k_fov);
   EXPECT_LT(PerspectiveLens::verticalFov(0.001f), XM_PI);
}

TEST(OrbitCameraTest, AZeroViewportDoesNotDivideByZero)
{
   OOrbitCamera camera;
   camera.setViewport(0, 0);

   EXPECT_FALSE(XMMatrixIsNaN(camera.projection()));
   EXPECT_FALSE(XMMatrixIsInfinite(camera.projection()));
}

TEST(OrbitCameraTest, TheViewportSetsTheAspectRatio)
{
   OOrbitCamera camera;
   camera.setViewport(1600, 800);
   const XMMATRIX projection {camera.projection()};

   EXPECT_NEAR(2.0f, XMVectorGetY(projection.r[1]) / XMVectorGetX(projection.r[0]), k_epsilon);
}

// ---------------------------------------------------------------------------------------
// Fly
// ---------------------------------------------------------------------------------------

class FlyCameraTest : public testing::Test
{
   protected:
      void SetUp() override { m_camera.place({0, 0, -5}, {0, 0, 1}, 1.0f, {0, 0, 0}); }

      OFlyCamera m_camera;
};

TEST_F(FlyCameraTest, TakesOverPositionAndDirection)
{
   for (const XMFLOAT3 look : {XMFLOAT3 {0, 0, 1}, XMFLOAT3 {1, 0, 0}, XMFLOAT3 {-1, 0, 0}, XMFLOAT3 {0, 0, -1}, XMFLOAT3 {0.6f, -0.48f, 0.64f}}) {
      m_camera.place({1, 2, 3}, look, 1.0f, {0, 0, 0});
      expectNear({1, 2, 3}, m_camera.position());
      expectNear(look, m_camera.forward());
   }
}

TEST_F(FlyCameraTest, AcceptsAnUnnormalizedDirection)
{
   m_camera.place({0, 0, 0}, {0, 0, 250}, 1.0f, {0, 0, 0});

   expectNear({0, 0, 1}, m_camera.forward());
}

// The hand-over from the orbit camera must not jump.
TEST_F(FlyCameraTest, ContinuesTheOrbitCamerasView)
{
   OOrbitCamera orbit;
   orbit.setViewport(800, 600);
   orbit.frame({1, 2, 3}, 4.0f);
   orbit.orbit(0.8f, 0.4f);
   m_camera.setViewport(800, 600);
   m_camera.place(orbit.position(), orbit.forward(), 4.0f, {1, 2, 3});

   for (const XMFLOAT3 point : {XMFLOAT3 {1, 2, 3}, XMFLOAT3 {3, 3, 3}, XMFLOAT3 {0, 1, 5}})
      expectNear(project(orbit, point), project(m_camera, point), 2e-3f);
}

TEST_F(FlyCameraTest, MovesAlongItsOwnAxes)
{
   m_camera.moveBy(1.0f, 0.0f, 0.0f);
   expectNear({0, 0, -4}, m_camera.position());
   m_camera.moveBy(0.0f, 2.0f, 0.0f);
   expectNear({2, 0, -4}, m_camera.position());
   m_camera.moveBy(0.0f, 0.0f, 3.0f);
   expectNear({2, 3, -4}, m_camera.position());
   m_camera.moveBy(-1.0f, -2.0f, -3.0f);
   expectNear({0, 0, -5}, m_camera.position());
}

TEST_F(FlyCameraTest, TurningChangesTheMovingDirection)
{
   m_camera.look(XM_PIDIV2, 0.0f);
   m_camera.moveBy(1.0f, 0.0f, 0.0f);

   expectNear({1, 0, -5}, m_camera.position());
}

// Strafe stays level and lift vertical, even with the nose up.
TEST_F(FlyCameraTest, StrafeAndLiftIgnoreThePitch)
{
   m_camera.look(0.0f, 1.0f);
   m_camera.moveBy(0.0f, 1.0f, 1.0f);
   expectNear({1, 1, -5}, m_camera.position());
   m_camera.moveBy(1.0f, 0.0f, 0.0f);
   EXPECT_GT(m_camera.position().y, 1.5f);   // forward does climb
}

TEST_F(FlyCameraTest, PitchStopsShortOfThePoles)
{
   for (const float push : {50.0f, -50.0f}) {
      m_camera.look(0.0f, push);
      EXPECT_NEAR(std::copysign(std::sin(1.55334f), push), m_camera.forward().y, 1e-5f);
      EXPECT_FALSE(XMMatrixIsNaN(m_camera.view()));
   }
}

TEST_F(FlyCameraTest, CannotLeaveTheRoamingSphere)
{
   m_camera.moveBy(1e6f, 0.0f, 0.0f);
   EXPECT_NEAR(100.0f, m_camera.position().z, 0.01f);
   m_camera.place({0, 5'000, 0}, {0, 0, 1}, 2.0f, {0, 0, 0});
   EXPECT_NEAR(200.0f, m_camera.position().y, 0.01f);
}

TEST_F(FlyCameraTest, TheModelStaysInsideTheDepthRange)
{
   for (const float back : {0.0f, 10.0f, 80.0f}) {
      m_camera.place({0, 0, -5 - back}, {0, 0, 1}, 1.0f, {0, 0, 0});
      EXPECT_TRUE(onScreen(project(m_camera, {0, 0, 1})));
      EXPECT_TRUE(onScreen(project(m_camera, {0, 0, -1})));
   }
}

TEST_F(FlyCameraTest, DegenerateInputsStayFinite)
{
   m_camera.setViewport(0, 0);
   m_camera.place({0, 0, 0}, {0, 0, 1}, 0.0f, {0, 0, 0});

   EXPECT_FALSE(XMMatrixIsNaN(m_camera.projection()));
   EXPECT_FALSE(XMMatrixIsInfinite(m_camera.projection()));
}
