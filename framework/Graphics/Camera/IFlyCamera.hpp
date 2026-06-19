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

#ifndef ANKA_GRAPHICS_CAMERA_IFLYCAMERA_HPP
#define ANKA_GRAPHICS_CAMERA_IFLYCAMERA_HPP

#include "ICamera.hpp"

namespace anka::Graphics::Camera
{
   // A free-flying ("fly" / spectator) camera: an eye that moves through the world
   // along its own axes and turns to look anywhere -- the first-person "free floating in
   // space" control (learnopengl's fly camera, RTR4 6.3). It adds that steering to
   // ICamera's read contract; the host hands it the keyboard + mouse intent each frame
   // and reads back view / projection like any other camera, so the renderer never knows
   // which camera it is looking through. It keeps a focus point (the model center) only
   // to cap how far it may roam and to bracket its depth range, never to aim.
   class IFlyCamera : public ICamera
   {
      public:

         // Seat the camera at world-space 'eye' looking along 'forward' (its yaw and
         // pitch are derived from that direction), sizing the depth range to a scene of
         // 'sceneRadius' centered on 'focus'. The seamless hand-off when free-look takes
         // over from another camera: place it exactly where that camera already was.
         virtual void place(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& forward,
                            float sceneRadius, const DirectX::XMFLOAT3& focus) = 0;

         // Translate along the camera's own axes by these world-space distances:
         // forward(+)/back along the look ray, right(+)/left strafe, world-up(+)/down
         // lift. The eye stays within a bounded distance of the focus so the fly can
         // roam freely but never lose the model off into the void.
         virtual void moveBy(float forward, float strafe, float lift) = 0;

         // Turn by these radians: yaw about world up, pitch about the camera right axis
         // (clamped shy of straight up/down so the view never flips).
         virtual void look(float deltaYaw, float deltaPitch) = 0;
   };
}

#endif // ANKA_GRAPHICS_CAMERA_IFLYCAMERA_HPP
