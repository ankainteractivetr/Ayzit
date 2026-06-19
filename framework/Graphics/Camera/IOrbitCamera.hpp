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

#ifndef ANKA_GRAPHICS_CAMERA_IORBITCAMERA_HPP
#define ANKA_GRAPHICS_CAMERA_IORBITCAMERA_HPP

#include "ICamera.hpp"

namespace anka::Graphics::Camera
{
   // A named camera viewpoint the host can snap to: a free perspective, or one of the
   // six axis-aligned orthographic views (the DCC / Unreal Engine convention). A
   // concrete camera interprets each as it sees fit -- the orbit camera orients to the
   // axis and switches its projection to orthographic for the six axis views.
   enum class StandardView { Perspective, Top, Bottom, Front, Back, Left, Right };

   // An inspection ("examine") camera: it always looks at a fixed target and is steered
   // by intent relative to that target -- frame this volume, orbit by this much, dolly
   // in -- the natural controls for turning a model over in the view (RTR4's examine
   // camera). It adds that steering to ICamera's read contract, so a renderer / view-
   // producer still depends only on ICamera while the host that drives the orbit
   // depends on this richer one.
   class IOrbitCamera : public ICamera
   {
      public:

         // Aim at 'center' and back off far enough that a sphere of 'radius' around it
         // fills the view -- the one-call "fit the model" reset.
         virtual void frame(const DirectX::XMFLOAT3& center, float radius) = 0;

         // Swing around the target: yaw about world up, pitch about the right axis
         // (clamped shy of the poles), both in radians.
         virtual void orbit(float deltaYaw, float deltaPitch) = 0;

         // Move toward / away from the target. 'factor' scales the distance, so < 1
         // zooms in and > 1 zooms out; the range is clamped to the model.
         virtual void dolly(float factor) = 0;

         // Snap to a named viewpoint (a free perspective, or an axis-aligned orthographic
         // view), re-fitting the framing to the current model bounds like a fresh frame().
         virtual void setStandardView(StandardView view) = 0;
   };
}

#endif // ANKA_GRAPHICS_CAMERA_IORBITCAMERA_HPP
