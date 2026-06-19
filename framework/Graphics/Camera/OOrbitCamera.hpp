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

#ifndef ANKA_GRAPHICS_CAMERA_OORBITCAMERA_HPP
#define ANKA_GRAPHICS_CAMERA_OORBITCAMERA_HPP

#include "IOrbitCamera.hpp"

namespace anka::Graphics::Camera
{
   // An orbit (turntable) camera: it always looks at a fixed target and circles
   // it on a sphere whose state is three numbers — yaw, pitch and distance — the
   // natural controls for inspecting a model (RTR4's "examine" camera). The eye
   // is derived from those on demand, so there is nothing to keep in sync. A
   // left-handed perspective is used throughout, matching the importer's
   // left-handed geometry (aiProcess_ConvertToLeftHanded).
   //
   // Plain value type, not pimpl'd: the whole state is a handful of floats and
   // the interface already speaks DirectXMath, so there is no implementation to
   // hide behind a pointer.
   class OOrbitCamera final : public IOrbitCamera
   {
      public:

         OOrbitCamera() = default;
         ~OOrbitCamera() noexcept override = default;

         void setViewport(std::uint32_t width, std::uint32_t height) override;
         void frame(const DirectX::XMFLOAT3& center, float radius) override;
         void orbit(float deltaYaw, float deltaPitch) override;
         void dolly(float factor) override;
         void setStandardView(StandardView view) override;

         DirectX::XMMATRIX view(void) const override;
         DirectX::XMMATRIX projection(void) const override;
         DirectX::XMFLOAT3 position(void) const override;
         DirectX::XMFLOAT3 forward(void) const override;

      private:

         // Vertical field of view, ~45°, fixed for a viewer.
         static constexpr float k_fovY {0.785398163f};

         DirectX::XMVECTOR offsetDirection(void) const;
         DirectX::XMVECTOR eyePoint(void) const;
         DirectX::XMVECTOR upVector(void) const;
         DirectX::XMMATRIX orthographic(float nearZ, float farZ) const;
         float             aspectRatio(void) const;
         float             clampDistance(float distance) const;
         float             framingDistance(void) const;
         void              applyOrientation(StandardView view);
         static float      clampPitch(float pitch);
         static float      clampZoom(float zoom);

         DirectX::XMFLOAT3 m_target {0.0f, 0.0f, 0.0f};
         float             m_distance {5.0f};
         float             m_radius {1.0f};
         float             m_yaw {DirectX::XM_PI};   // radians, about world up (+Y); PI = look from the far side
         float             m_pitch {0.35f};          // radians, above the horizon
         std::uint32_t     m_width {1};
         std::uint32_t     m_height {1};

         // The six axis views switch to an orthographic projection (no perspective
         // distortion); m_orthoZoom scales its half-extent, so the wheel still zooms in
         // ortho. Free perspective is the default; orbiting (a drag) returns to it.
         bool  m_orthographic {false};
         float m_orthoZoom {1.0f};
   };
}

#endif // ANKA_GRAPHICS_CAMERA_OORBITCAMERA_HPP
