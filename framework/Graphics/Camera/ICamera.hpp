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

#ifndef ANKA_GRAPHICS_CAMERA_ICAMERA_HPP
#define ANKA_GRAPHICS_CAMERA_ICAMERA_HPP

#include <DirectXMath.h>

#include <cstdint>

namespace anka::Graphics::Camera
{
   // A viewing camera, reduced to what a renderer / view-producer reads from it: the
   // two matrices it needs (view and projection), its own world-space position (for
   // specular lighting) and the direction it looks along. How the camera *moves* is
   // not here -- that is the steering contract of a concrete kind (IOrbitCamera, which
   // examines a target; IFlyCamera, which roams free), so a view-producer depends on
   // this narrow read interface alone and never on how the eye got where it is.
   //
   // Matrices are DirectXMath (the renderer's math); they are returned by value, each
   // derived from the camera's current state, so there is no stale cache.
   class ICamera
   {
      public:

         virtual ~ICamera() noexcept = default;

         // The output size in pixels -- sets the projection's aspect ratio.
         virtual void setViewport(std::uint32_t width, std::uint32_t height) = 0;

         virtual DirectX::XMMATRIX view(void) const = 0;
         virtual DirectX::XMMATRIX projection(void) const = 0;
         virtual DirectX::XMFLOAT3 position(void) const = 0;

         // The unit world-space direction the camera looks along -- the seam another
         // camera reads to take over the view exactly where this one left off.
         virtual DirectX::XMFLOAT3 forward(void) const = 0;
   };
}

#endif // ANKA_GRAPHICS_CAMERA_ICAMERA_HPP
