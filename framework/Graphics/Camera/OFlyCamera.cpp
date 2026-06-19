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
#include "OFlyCamera.hpp"

#include <algorithm>
#include <cmath>

using namespace anka::Graphics::Camera;
using namespace DirectX;


namespace
{
   // World up (+Y): the fly keeps its strafe level and lifts straight up against it.
   constexpr XMFLOAT3 k_worldUp {0.0f, 1.0f, 0.0f};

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
void OFlyCamera::setViewport(std::uint32_t width, std::uint32_t height)
{
   m_width  = (std::max)(width, 1u);
   m_height = (std::max)(height, 1u);
}
// -----------------------------------------------------------------------------
// Seat the eye and recover the heading from the look direction: pitch is its rise
// above the horizon, yaw its bearing about world up. The depth range tracks the scene
// size so a fly placed far out still resolves depth.
void OFlyCamera::place(const XMFLOAT3& eye, const XMFLOAT3& forward, float sceneRadius, const XMFLOAT3& focus)
{
   const XMVECTOR dir = XMVector3Normalize(XMLoadFloat3(&forward));
   const float sinPitch = (std::max)(-1.0f, (std::min)(1.0f, XMVectorGetY(dir)));

   m_focus       = focus;                 // set focus + radius first: clampToFocus reads both
   m_sceneRadius = (std::max)(sceneRadius, 0.001f);
   m_pitch       = clampPitch(std::asin(sinPitch));
   m_yaw         = std::atan2(XMVectorGetX(dir), XMVectorGetZ(dir));
   XMStoreFloat3(&m_position, clampToFocus(XMLoadFloat3(&eye)));   // bound holds from the first frame
}
// -----------------------------------------------------------------------------
// Step along the heading's own axes: forward along the look ray (a true fly, so it
// climbs and dives with the pitch), strafe along the level right axis, lift along
// world up -- summed into the eye. Distances are world units, scaled by the caller.
void OFlyCamera::moveBy(float forward, float strafe, float lift)
{
   XMVECTOR eye = XMLoadFloat3(&m_position);

   eye = XMVectorAdd(eye, XMVectorScale(lookDirection(), forward));
   eye = XMVectorAdd(eye, XMVectorScale(rightAxis(), strafe));
   eye = XMVectorAdd(eye, XMVectorScale(XMLoadFloat3(&k_worldUp), lift));

   XMStoreFloat3(&m_position, clampToFocus(eye));
}
// -----------------------------------------------------------------------------
void OFlyCamera::look(float deltaYaw, float deltaPitch)
{
   m_yaw  += deltaYaw;
   m_pitch = clampPitch(m_pitch + deltaPitch);
}

// -----------------------------------------------------------------------------
// Derived matrices
// -----------------------------------------------------------------------------
XMMATRIX OFlyCamera::view(void) const
{
   return XMMatrixLookToLH(XMLoadFloat3(&m_position), lookDirection(), XMLoadFloat3(&k_worldUp));
}
// -----------------------------------------------------------------------------
// Near / far bracket the model from wherever the fly is (far = distance to the focus
// plus the model's far side), with a 1000:1 ratio that keeps the 32-bit depth buffer
// precise -- so the model stays inside the frustum out to the roam cap, the orbit
// camera's far = distance + radius*2 recipe applied to a free eye.
XMMATRIX OFlyCamera::projection(void) const
{
   const float farZ  = distanceToFocus() + m_sceneRadius * 2.0f;
   const float nearZ = nearPlane(farZ);

   return XMMatrixPerspectiveFovLH(k_fovY, aspectRatio(), nearZ, farZ);
}
// -----------------------------------------------------------------------------
XMFLOAT3 OFlyCamera::position(void) const
{
   return m_position;
}
// -----------------------------------------------------------------------------
XMFLOAT3 OFlyCamera::forward(void) const
{
   XMFLOAT3 result;
   XMStoreFloat3(&result, lookDirection());

   return result;
}

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------
// The unit look ray from (yaw, pitch): yaw sweeps it about +Y, pitch lifts it off the
// horizon. At yaw 0 / pitch 0 it points down +Z (the left-handed forward).
XMVECTOR OFlyCamera::lookDirection(void) const
{
   const float cosPitch = std::cos(m_pitch);

   return XMVectorSet(cosPitch * std::sin(m_yaw), std::sin(m_pitch), cosPitch * std::cos(m_yaw), 0.0f);
}
// -----------------------------------------------------------------------------
// The level right axis (world-up x forward), so strafing never tilts out of horizontal
// even while the look ray is pitched up or down.
XMVECTOR OFlyCamera::rightAxis(void) const
{
   return XMVector3Normalize(XMVector3Cross(XMLoadFloat3(&k_worldUp), lookDirection()));
}
// -----------------------------------------------------------------------------
// Pull the eye back onto the bounding sphere (radius k_maxModelDistance model radii,
// centered on the focus) when a step would push it past -- so the fly is free inside the
// bound and simply stops at the surface, never drifting off into the empty void.
XMVECTOR OFlyCamera::clampToFocus(XMVECTOR eye) const
{
   const XMVECTOR focus  = XMLoadFloat3(&m_focus);
   const XMVECTOR offset = XMVectorSubtract(eye, focus);
   const float    dist   = XMVectorGetX(XMVector3Length(offset));
   const float    maxDist = k_maxModelDistance * m_sceneRadius;

   if (dist <= maxDist)   // in bounds (maxDist >= 0.1, so dist here is never near zero below)
      return eye;

   return XMVectorAdd(focus, XMVectorScale(offset, maxDist / dist));
}
// -----------------------------------------------------------------------------
// World-space distance from the eye to the focus (the model center) -- the term the
// projection needs to size its far plane to the model from anywhere in the roam.
float OFlyCamera::distanceToFocus(void) const
{
   const XMVECTOR offset = XMVectorSubtract(XMLoadFloat3(&m_position), XMLoadFloat3(&m_focus));

   return XMVectorGetX(XMVector3Length(offset));
}
// -----------------------------------------------------------------------------
float OFlyCamera::aspectRatio(void) const
{
   return static_cast<float>(m_width) / static_cast<float>(m_height);
}
// -----------------------------------------------------------------------------
// Stop just shy of straight up/down so the look-to "up" vector never degenerates (the
// same ~89-degree limit the orbit camera's pitch uses).
float OFlyCamera::clampPitch(float pitch)
{
   constexpr float limit = 1.55334f;

   return (std::max)(-limit, (std::min)(limit, pitch));
}
// -----------------------------------------------------------------------------
