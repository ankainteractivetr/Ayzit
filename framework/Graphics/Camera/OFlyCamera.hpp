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

#ifndef ANKA_GRAPHICS_CAMERA_OFLYCAMERA_HPP
#define ANKA_GRAPHICS_CAMERA_OFLYCAMERA_HPP

#include "IFlyCamera.hpp"

namespace anka::Graphics::Camera
{
   // The free-fly camera: a world-space eye plus a yaw / pitch heading, the minimal
   // state a first-person fly needs. The eye moves along the heading's own axes and the
   // heading turns with the mouse; a fixed left-handed perspective (matching the
   // importer's left-handed geometry) is derived from the two on demand, so nothing is
   // cached. Plain value type, not pimpl'd -- the whole state is a handful of floats and
   // the interface already speaks DirectXMath.
   class OFlyCamera final : public IFlyCamera
   {
      public:

         OFlyCamera() = default;
         ~OFlyCamera() noexcept override = default;

         void setViewport(std::uint32_t width, std::uint32_t height) override;

         void place(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& forward,
                    float sceneRadius, const DirectX::XMFLOAT3& focus) override;
         void moveBy(float forward, float strafe, float lift) override;
         void look(float deltaYaw, float deltaPitch) override;

         DirectX::XMMATRIX view(void) const override;
         DirectX::XMMATRIX projection(void) const override;
         DirectX::XMFLOAT3 position(void) const override;
         DirectX::XMFLOAT3 forward(void) const override;

      private:

         // Vertical field of view, ~45 deg, matching the orbit camera so the hand-off
         // does not visibly change the lens.
         static constexpr float k_fovY {0.785398163f};

         // The fly may roam to at most this many model radii from the focus, so it can
         // circle and back off freely but never lose the model into the void. Measured in
         // radii (like the orbit camera's 40-radius dolly cap), so it scales with the model.
         static constexpr float k_maxModelDistance {100.0f};

         DirectX::XMVECTOR lookDirection(void) const;
         DirectX::XMVECTOR rightAxis(void) const;
         DirectX::XMVECTOR clampToFocus(DirectX::XMVECTOR eye) const;
         float             distanceToFocus(void) const;
         float             aspectRatio(void) const;
         static float      clampPitch(float pitch);

         DirectX::XMFLOAT3 m_position {0.0f, 0.0f, 0.0f};
         DirectX::XMFLOAT3 m_focus {0.0f, 0.0f, 0.0f};   // model center: bounds the roam + brackets depth, never aimed at
         float             m_yaw {0.0f};          // radians, about world up (+Y)
         float             m_pitch {0.0f};        // radians, above the horizon
         float             m_sceneRadius {1.0f};  // depth-range scale, set by place()
         std::uint32_t     m_width {1};
         std::uint32_t     m_height {1};
   };
}

#endif // ANKA_GRAPHICS_CAMERA_OFLYCAMERA_HPP
