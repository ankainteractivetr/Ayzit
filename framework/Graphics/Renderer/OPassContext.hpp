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

#ifndef ANKA_GRAPHICS_RENDERER_OPASSCONTEXT_HPP
#define ANKA_GRAPHICS_RENDERER_OPASSCONTEXT_HPP

#include <d3d12.h>
#include <DirectXMath.h>

#include <cstdint>

struct ID3D12GraphicsCommandList;

namespace anka::Graphics::D3D12 { class OD3D12Context; class ORenderTargetPool; class OFrameDescriptorRing; }

namespace anka::Graphics::Renderer
{
   struct RenderView;
   struct LightSet;
   class OIblBaker;

   // The per-frame parameter object threaded into every render pass. A plain bundle
   // of borrowed handles -- it owns nothing. The orchestrator rebuilds it each frame
   // (cmd / frameIndex / view / lights / the ring slot RTV the frame resolves into,
   // set from the open frame). A "setup" variant, with the per-frame fields left null,
   // is passed to build() and onResize(), where only the device-side fields (ctx, the
   // shared target pool + descriptor ring, the surface size) are valid. This is the
   // single seam a pass talks through, replacing a global blackboard with one explicit
   // struct (DI).
   struct OPassContext
   {
      anka::Graphics::D3D12::OD3D12Context* ctx {nullptr};
      ID3D12GraphicsCommandList*            cmd {nullptr};
      std::uint32_t                         frameIndex {0};

      const RenderView* view {nullptr};
      const LightSet*   lights {nullptr};

      // The compositor ring slot (LDR R8G8B8A8) this frame composites into. The final
      // pass binds it as its render target; deferred passes render into the shared pool
      // first. Valid only in the per-frame (execute) context, default for setup.
      D3D12_CPU_DESCRIPTOR_HANDLE backBufferRtv {};

      // The surface size, valid in every context (setup included, where the view is
      // null) so onResize()/build() can size their targets.
      std::uint32_t width {0};
      std::uint32_t height {0};

      // The renderer-owned collaborators a pass shares: the offscreen render targets
      // (G-buffer, HDR, SSAO, bloom) and the per-frame shader-visible descriptor ring.
      // Filled from Phase 1 on; null while only the forward (geometry-only) path runs.
      anka::Graphics::D3D12::ORenderTargetPool*    targets {nullptr};
      anka::Graphics::D3D12::OFrameDescriptorRing* descriptors {nullptr};

      // The baked image-based-lighting resources (environment + irradiance + prefilter
      // cubemaps + BRDF LUT), shared by the skybox + lighting passes. Null until built.
      OIblBaker* ibl {nullptr};

      // The two shadow maps (the fixed sun + the camera light) and their light view-
      // projections, written by the geometry pass (which renders each depth-from-light)
      // and read by the lighting + grid passes (the PCF compare). Within one frame the
      // chain shares this context, so the producer fills these before the consumers read.
      D3D12_CPU_DESCRIPTOR_HANDLE sunShadowSrv {};
      D3D12_CPU_DESCRIPTOR_HANDLE cameraShadowSrv {};
      DirectX::XMFLOAT4X4         sunShadowViewProj {};
      DirectX::XMFLOAT4X4         cameraShadowViewProj {};
   };
}

#endif // ANKA_GRAPHICS_RENDERER_OPASSCONTEXT_HPP
