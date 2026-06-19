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
#include "OOrbitCamera.hpp"

#include <algorithm>
#include <cmath>

using namespace anka::Graphics::Camera;
using namespace DirectX;


namespace
{
   // The near plane derived from a model-relative far, never absolute. A fixed-meter
   // floor would exceed farZ for a sub-mm or degenerate (zero-extent) model, inverting
   // the projection (nearZ > farZ) into a black/clipped viewport. Stay under farZ*0.5.
   float nearPlane(float farZ)
   {
      const float floored = (std::max)(farZ / 1000.0f, 1.0e-4f);

      return (std::min)(floored, farZ * 0.5f);
   }
}


// -----------------------------------------------------------------------------
// Steering
// -----------------------------------------------------------------------------
void OOrbitCamera::setViewport(std::uint32_t width, std::uint32_t height)
{
   m_width  = (std::max)(width, 1u);
   m_height = (std::max)(height, 1u);
}
// -----------------------------------------------------------------------------
// Distance to fit a sphere of 'radius' in the vertical field of view, with a
// small margin so the model never quite touches the edges.
void OOrbitCamera::frame(const XMFLOAT3& center, float radius)
{
   m_target   = center;
   m_radius   = (std::max)(radius, 0.001f);
   m_distance = framingDistance();

   m_yaw          = XM_PI;   // open looking from the far side (the reverse of the default front)
   m_pitch        = 0.35f;
   m_orthographic = false;   // a freshly framed model opens in free perspective
   m_orthoZoom    = 1.0f;
}
// -----------------------------------------------------------------------------
// A drag always means free inspection, so it drops any axis/orthographic preset and
// resumes the perspective orbit from the current angles.
void OOrbitCamera::orbit(float deltaYaw, float deltaPitch)
{
   m_orthographic = false;
   m_yaw  += deltaYaw;
   m_pitch = clampPitch(m_pitch + deltaPitch);
}
// -----------------------------------------------------------------------------
// Perspective zooms by moving the eye; orthographic has no perspective, so it zooms by
// scaling the projection's half-extent instead.
void OOrbitCamera::dolly(float factor)
{
   if (m_orthographic)
      m_orthoZoom = clampZoom(m_orthoZoom * factor);
   else
      m_distance = clampDistance(m_distance * factor);
}
// -----------------------------------------------------------------------------
// Snap to a named view: orient to the axis, switch projection, and re-fit the framing
// (distance + zoom) so the model fills the view regardless of the prior camera state.
void OOrbitCamera::setStandardView(StandardView view)
{
   m_orthographic = view != StandardView::Perspective;
   m_orthoZoom    = 1.0f;
   m_distance     = framingDistance();

   applyOrientation(view);
}

// -----------------------------------------------------------------------------
// Derived matrices
// -----------------------------------------------------------------------------
XMMATRIX OOrbitCamera::view(void) const
{
   return XMMatrixLookAtLH(eyePoint(), XMLoadFloat3(&m_target), upVector());
}
// -----------------------------------------------------------------------------
// Near/far bracket the model with a fixed 1000:1 ratio, which keeps the 32-bit
// depth buffer precise regardless of how far the camera has dollied.
XMMATRIX OOrbitCamera::projection(void) const
{
   const float farZ  = m_distance + m_radius * 2.0f;
   const float nearZ = nearPlane(farZ);

   if (m_orthographic)
      return orthographic(nearZ, farZ);

   return XMMatrixPerspectiveFovLH(k_fovY, aspectRatio(), nearZ, farZ);
}
// -----------------------------------------------------------------------------
XMFLOAT3 OOrbitCamera::position(void) const
{
   XMFLOAT3 result;
   XMStoreFloat3(&result, eyePoint());

   return result;
}
// -----------------------------------------------------------------------------
// The look direction is target - eye, and the eye sits at target + offsetDirection,
// so the unit look ray is simply the negated (already unit) offset direction.
XMFLOAT3 OOrbitCamera::forward(void) const
{
   XMFLOAT3 result;
   XMStoreFloat3(&result, XMVectorNegate(offsetDirection()));

   return result;
}

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------
// The unit direction from the target out to the eye, from spherical (yaw, pitch).
XMVECTOR OOrbitCamera::offsetDirection(void) const
{
   const float cosPitch = std::cos(m_pitch);

   return XMVectorSet(cosPitch * std::sin(m_yaw), std::sin(m_pitch), cosPitch * std::cos(m_yaw), 0.0f);
}
// -----------------------------------------------------------------------------
XMVECTOR OOrbitCamera::eyePoint(void) const
{
   return XMVectorAdd(XMLoadFloat3(&m_target), XMVectorScale(offsetDirection(), m_distance));
}
// -----------------------------------------------------------------------------
// Near the poles (a straight up/down look, the Top/Bottom views) the usual +Y up is
// parallel to the look ray and degenerates, so swing up to +Z there (the same fix the
// shadow frustum uses). Elsewhere +Y up keeps the horizon level.
XMVECTOR OOrbitCamera::upVector(void) const
{
   const float dirY = std::sin(m_pitch);   // offsetDirection().y

   return std::abs(dirY) > 0.99f ? XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f) : XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
}
// -----------------------------------------------------------------------------
// An orthographic box sized to the framed model (half-extent = radius x zoom), so the
// model fills the view with no perspective; the wheel scales the zoom (see dolly()).
XMMATRIX OOrbitCamera::orthographic(float nearZ, float farZ) const
{
   const float aspect     = aspectRatio();
   const float halfHeight = (std::max)(m_radius, m_radius / aspect) * m_orthoZoom;   // fit the model in portrait too
   const float halfWidth  = halfHeight * aspect;

   return XMMatrixOrthographicLH(halfWidth * 2.0f, halfHeight * 2.0f, nearZ, farZ);
}
// -----------------------------------------------------------------------------
// The distance that fits a sphere of m_radius in the vertical field of view, with a
// small margin -- the shared "fit the model" backoff used by frame() and the presets.
float OOrbitCamera::framingDistance(void) const
{
   return m_radius / std::sin(k_fovY * 0.5f) * 1.3f;
}
// -----------------------------------------------------------------------------
// The yaw/pitch that put the eye on each named side (offsetDirection is target->eye):
// Top/Bottom look straight down/up (+-90 deg pitch, the pole case upVector handles).
void OOrbitCamera::applyOrientation(StandardView view)
{
   switch (view) {
      case StandardView::Top:    m_yaw = 0.0f;       m_pitch =  XM_PIDIV2; break;
      case StandardView::Bottom: m_yaw = 0.0f;       m_pitch = -XM_PIDIV2; break;
      case StandardView::Back:   m_yaw = XM_PI;      m_pitch = 0.0f;       break;
      case StandardView::Right:  m_yaw = XM_PIDIV2;  m_pitch = 0.0f;       break;
      case StandardView::Left:   m_yaw = -XM_PIDIV2; m_pitch = 0.0f;       break;
      case StandardView::Front:  m_yaw = 0.0f;       m_pitch = 0.0f;       break;
      default:                   m_yaw = XM_PI;      m_pitch = 0.35f;      break;   // Perspective (far-side default)
   }
}
// -----------------------------------------------------------------------------
float OOrbitCamera::aspectRatio(void) const
{
   return static_cast<float>(m_width) / static_cast<float>(m_height);
}
// -----------------------------------------------------------------------------
float OOrbitCamera::clampDistance(float distance) const
{
   const float minimum = m_radius * 0.05f;
   const float maximum = m_radius * 40.0f;

   return (std::max)(minimum, (std::min)(maximum, distance));
}
// -----------------------------------------------------------------------------
// Stop a free orbit below the ~81.9-degree pitch where upVector() swaps +Y for the +Z
// pole basis: crossing that band mid-drag snaps the view roll. The discrete Top/Bottom
// presets set m_pitch directly (applyOrientation), so they still reach the +-90 poles.
float OOrbitCamera::clampPitch(float pitch)
{
   constexpr float limit = 1.39626f;   // ~80 degrees, just under the +Z up-flip threshold

   return (std::max)(-limit, (std::min)(limit, pitch));
}
// -----------------------------------------------------------------------------
// The orthographic zoom range, mirroring clampDistance's 0.05x..40x window so the
// wheel cannot shrink the view to nothing or blow it up past the model.
float OOrbitCamera::clampZoom(float zoom)
{
   return (std::max)(0.05f, (std::min)(40.0f, zoom));
}
// -----------------------------------------------------------------------------
