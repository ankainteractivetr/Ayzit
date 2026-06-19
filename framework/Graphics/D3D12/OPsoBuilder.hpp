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

#ifndef ANKA_GRAPHICS_D3D12_OPSOBUILDER_HPP
#define ANKA_GRAPHICS_D3D12_OPSOBUILDER_HPP

#include <d3d12.h>
#include <winrt/base.h>

#include <cstddef>

namespace anka::Graphics::D3D12
{
   // Fluent builder for a graphics pipeline state object. A fresh builder starts at
   // sensible opaque defaults (solid fill, back-face cull, depth test+write LESS, one
   // sample, triangle list, full write mask); the chained setters override only what
   // a pass cares about. It centralizes the render-target / depth / sample-count
   // choices each PSO must keep in step, and keeps PSO creation to a few readable
   // lines. The bytecode and input-layout pointers must outlive the build() call.
   class OPsoBuilder
   {
      public:

         OPsoBuilder();

         OPsoBuilder& rootSignature(ID3D12RootSignature* rootSignature);
         OPsoBuilder& vertexShader(const void* bytecode, std::size_t bytes);
         OPsoBuilder& pixelShader(const void* bytecode, std::size_t bytes);
         OPsoBuilder& inputLayout(const D3D12_INPUT_ELEMENT_DESC* elements, UINT count);
         OPsoBuilder& renderTarget(DXGI_FORMAT format);

         // Bind multiple render-target formats (a G-buffer / MRT pass). 'count' is
         // clamped to the eight D3D12 allows.
         OPsoBuilder& renderTargets(const DXGI_FORMAT* formats, UINT count);

         // No color targets, depth only (a shadow-map pass).
         OPsoBuilder& noRenderTargets(void);

         OPsoBuilder& depthStencil(DXGI_FORMAT format);

         // Constant + slope-scaled depth bias (a shadow pass, to suppress acne).
         OPsoBuilder& depthBias(int constant, float slopeScaled, float clamp);

         // Turn the depth test + write off (a fullscreen pass: lighting, SSAO, bloom,
         // tone-map). Leaves the DSV format UNKNOWN so the PSO needs no depth target.
         OPsoBuilder& disableDepth(void);

         OPsoBuilder& cullMode(D3D12_CULL_MODE mode);
         OPsoBuilder& sampleCount(UINT count);

         // The polygon fill (solid is the default; wireframe draws triangle edges only).
         OPsoBuilder& fillMode(D3D12_FILL_MODE mode);

         // The primitive class the IA feeds (triangle is the default; point renders each
         // vertex as a one-pixel fragment -- the point-cloud view, D3D12 has no point fill).
         OPsoBuilder& primitiveTopologyType(D3D12_PRIMITIVE_TOPOLOGY_TYPE type);

         // Straight-alpha "over" blending (src.a, 1-src.a) for an overlay pass that
         // composites onto an already-written target -- the grid fading into the sky.
         OPsoBuilder& alphaBlend(void);

         winrt::com_ptr<ID3D12PipelineState> build(ID3D12Device* device) const;

      private:

         D3D12_GRAPHICS_PIPELINE_STATE_DESC m_desc {};
   };
}

#endif // ANKA_GRAPHICS_D3D12_OPSOBUILDER_HPP
