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

#ifndef ANKA_GRAPHICS_RENDERER_RENDERTARGETS_HPP
#define ANKA_GRAPHICS_RENDERER_RENDERTARGETS_HPP

#include <dxgiformat.h>

namespace anka::Graphics::Renderer
{
   // The names + formats of the renderer's offscreen targets, in one place so the pool
   // that creates them and the pipeline states that render into them never drift apart.
   // The deferred geometry pass writes the three G-buffer targets; later phases add the
   // HDR, SSAO and bloom targets here. A target is keyed by name in ORenderTargetPool.
   //
   // G-buffer channel packing (a compact metallic-roughness layout, RTR4 §20 / learnopengl
   // "Deferred Shading"): albedo.rgb + baked occlusion; world-space normal + roughness;
   // emissive.rgb + metallic. World position is reconstructed from depth in the lighting
   // pass rather than stored, so the G-buffer stays three render targets wide.

   inline constexpr const wchar_t* k_gAlbedoAoTarget      {L"gAlbedoAO"};
   inline constexpr const wchar_t* k_gNormalRoughTarget   {L"gNormalRough"};
   inline constexpr const wchar_t* k_gEmissiveMetalTarget {L"gEmissiveMetal"};

   inline constexpr DXGI_FORMAT k_gAlbedoAoFormat      {DXGI_FORMAT_R8G8B8A8_UNORM};
   inline constexpr DXGI_FORMAT k_gNormalRoughFormat   {DXGI_FORMAT_R16G16B16A16_FLOAT};
   inline constexpr DXGI_FORMAT k_gEmissiveMetalFormat {DXGI_FORMAT_R8G8B8A8_UNORM};

   // The linear HDR target the lighting + skybox passes write and bloom reads; the
   // tone-map/resolve pass turns it into the LDR ring slot. Float so highlights keep
   // their energy above 1.0 for tone-mapping and bloom (learnopengl "HDR" / RTR4 §8).
   inline constexpr const wchar_t* k_hdrSceneTarget {L"hdrScene"};
   inline constexpr DXGI_FORMAT    k_hdrSceneFormat {DXGI_FORMAT_R16G16B16A16_FLOAT};

   // The two bloom ping-pong targets: the bright-pass writes one, then the separable
   // Gaussian blur bounces between them; the resolve pass adds the result back to the
   // HDR scene (learnopengl "Bloom", RTR4 §12.1). A small float format -- bloom is a
   // low-frequency glow, so the low-bit-depth packed float is plenty.
   inline constexpr const wchar_t* k_bloomATarget {L"bloomA"};
   inline constexpr const wchar_t* k_bloomBTarget {L"bloomB"};
   inline constexpr DXGI_FORMAT    k_bloomFormat  {DXGI_FORMAT_R11G11B10_FLOAT};

   // The SSAO occlusion factor (raw, then blurred to remove the noise tiling). A single
   // 8-bit channel is enough -- it modulates the ambient term in the lighting pass.
   inline constexpr const wchar_t* k_ssaoRawTarget  {L"ssaoRaw"};
   inline constexpr const wchar_t* k_ssaoBlurTarget {L"ssaoBlur"};
   inline constexpr DXGI_FORMAT    k_ssaoFormat     {DXGI_FORMAT_R8_UNORM};
}

#endif // ANKA_GRAPHICS_RENDERER_RENDERTARGETS_HPP
