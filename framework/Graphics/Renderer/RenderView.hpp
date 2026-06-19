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

#ifndef ANKA_GRAPHICS_RENDERER_RENDERVIEW_HPP
#define ANKA_GRAPHICS_RENDERER_RENDERVIEW_HPP

#include <DirectXMath.h>

#include <cstdint>

namespace anka::Graphics::Renderer
{
   // The fixed sun: a back-right isometric key light (toward-light = right +X, up +Y,
   // back -Z, ~45 deg azimuth / ~35 deg elevation). World-space and CONSTANT -- it never
   // follows the camera, so its shadow stays put as the model is orbited. Shared by the
   // per-frame view's default and the IBL bake so the sky + the shading agree.
   inline constexpr DirectX::XMFLOAT4 k_sunDirection {0.58f, 0.57f, -0.58f, 0.0f};

   // The camera-derived view of the scene a pass needs for one frame: the combined
   // view-projection (row-major, NOT transposed -- a pass transposes on upload to
   // reproduce the row-vector mul(vector, matrix) convention), the world-space
   // camera position, and the target's pixel size. The orchestrator fills it once
   // per frame from the active camera; passes only read it. A plain value type, so
   // it can later be snapshotted across a thread boundary without owning anything.
   struct RenderView
   {
      DirectX::XMFLOAT4X4 viewProj {};   // overwritten every frame before any pass reads it
      DirectX::XMFLOAT4   cameraPos {0.0f, 0.0f, 0.0f, 1.0f};

      // The fixed directional sun ("toward the light", world space; see k_sunDirection):
      // it never moves with the camera, so its shadow stays anchored in the world.
      DirectX::XMFLOAT4 sunDir {k_sunDirection};

      // The camera key light (a viewport headlamp lifted OFF the eye): a light exactly at
      // the eye casts every shadow onto the hidden far side of the model, so it appears to
      // cast none -- spotPos is the eye nudged up and to the side, an off-axis key whose
      // shadow falls where the viewer can see it. It aims along cameraSpotDir at the model
      // center. The lighting, the spot's perspective shadow frustum and the grid floor
      // shadow all read the SAME spotPos, so the lit pool and its shadow never disagree.
      DirectX::XMFLOAT4 spotPos {0.0f, 0.0f, 0.0f, 1.0f};
      DirectX::XMFLOAT4 cameraSpotDir {0.0f, 0.0f, 1.0f, 0.0f};
      float             cameraSpotRefDist {1.0f};   // spot -> model distance (inverse-square reference)
      float             cameraSpotRange {2.5f};     // max reach (world units)

      std::uint32_t viewportWidth {0};
      std::uint32_t viewportHeight {0};

      // The on-viewport controls' choices, read by the passes that honor them: whether
      // to paint the ground grid and the skybox, how to shade the model (0 lit, 1 unlit,
      // 2 lighting-only) and how to fill it (0 solid, 1 wireframe, 2 point). All POD, so
      // they ride the per-frame snapshot to the render worker for free. The view preset
      // is NOT here -- it is already baked into viewProj by the camera.
      bool          showGrid {true};
      bool          showSkybox {true};
      std::uint32_t shadingMode {0};
      std::uint32_t fillMode {0};

      // The world-space ground the grid plane sits on (the model's lowest point) and a
      // model-scale hint (its bounding radius) the grid derives its cell size + fade from.
      float groundY {0.0f};
      float gridScale {1.0f};
   };
}

#endif // ANKA_GRAPHICS_RENDERER_RENDERVIEW_HPP
