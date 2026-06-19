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

#ifndef ANKA_GRAPHICS_OVERLAY_OAXISGIZMO_HPP
#define ANKA_GRAPHICS_OVERLAY_OAXISGIZMO_HPP

#include <DirectXMath.h>

#include <memory>

struct ID2D1DeviceContext;
struct IDWriteFactory;

namespace anka::Graphics::Overlay
{
   // A DCC-style orientation gizmo: the world X/Y/Z axes drawn as a small colored
   // triad (X red, Y green, Z blue, the modeling-tool convention) in a corner of a
   // 3D viewport, turning with the camera so the viewer always knows which way is
   // which. A pure Direct2D overlay painter — per the project rule that on-viewport
   // UI is Direct2D — it projects each signed axis through the camera's view rotation
   // and paints them back-to-front (the painter's algorithm) so nearer arms overlay
   // farther ones. The label format is device-independent and cached; brushes are
   // device-dependent and made per call, so a re-created device is safe.
   //
   // All inputs are in DIPs; the caller is expected to have applied any DPI scale to
   // the device context, so the gizmo and its labels stay crisp at every scale.
   class OAxisGizmo
   {
      public:

         OAxisGizmo();
         ~OAxisGizmo() noexcept;

         OAxisGizmo(const OAxisGizmo&) = delete;
         OAxisGizmo& operator=(const OAxisGizmo&) = delete;

         // Paint the triad centered at (centreX, centreY) with arms of 'radius', the
         // axes oriented by 'view' (the camera's world->view matrix; only its
         // rotation is read, translation and projection are ignored).
         void draw(ID2D1DeviceContext* context, IDWriteFactory* dwrite,
                   const DirectX::XMFLOAT4X4& view,
                   float centreX, float centreY, float radius);

      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_OVERLAY_OAXISGIZMO_HPP
