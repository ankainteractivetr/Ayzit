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

#ifndef ANKA_GRAPHICS_CAMERA_PERSPECTIVELENS_HPP
#define ANKA_GRAPHICS_CAMERA_PERSPECTIVELENS_HPP

#include <DirectXMath.h>

#include <algorithm>
#include <cmath>

// The lens the orbit and the free-fly camera share. Both must show the same picture from
// the same place, or switching between them would make the model jump.
namespace anka::Graphics::Camera::PerspectiveLens
{
   // The field of view across the SHORTER side of the viewport, ~45 degrees, fixed for a viewer.
   inline constexpr float k_fov {0.785398163f};

   // The near plane derived from a model-relative far, never absolute. A fixed-meter
   // floor would exceed farZ for a sub-mm or degenerate (zero-extent) model, inverting
   // the projection (nearZ > farZ) into a black/clipped viewport. Stay under farZ*0.5.
   inline float nearPlane(float farZ)
   {
      const float floored = (std::max)(farZ / 1000.0f, 1.0e-4f);

      return (std::min)(floored, farZ * 0.5f);
   }

   // The vertical field of view for a viewport of this aspect ratio (width / height). A
   // landscape viewport uses k_fov as it is. A portrait one widens it until k_fov fits
   // across the width, so a model framed for k_fov is never cut off at the sides.
   inline float verticalFov(float aspect)
   {
      if (aspect >= 1.0f)
         return k_fov;

      return 2.0f * std::atan(std::tan(k_fov * 0.5f) / aspect);
   }

   inline DirectX::XMMATRIX projection(float aspect, float farZ)
   {
      return DirectX::XMMatrixPerspectiveFovLH(verticalFov(aspect), aspect, nearPlane(farZ), farZ);
   }
}

#endif // ANKA_GRAPHICS_CAMERA_PERSPECTIVELENS_HPP
