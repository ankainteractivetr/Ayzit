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


#include "pch.h"
#include "OPsoBuilder.hpp"

using namespace anka::Graphics::D3D12;


namespace
{
   D3D12_RASTERIZER_DESC defaultRasterizer(void)
   {
      D3D12_RASTERIZER_DESC desc {};
      desc.FillMode        = D3D12_FILL_MODE_SOLID;
      desc.CullMode        = D3D12_CULL_MODE_BACK;
      desc.DepthClipEnable = TRUE;

      return desc;
   }

   D3D12_BLEND_DESC defaultBlend(void)
   {
      D3D12_BLEND_DESC desc {};
      desc.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

      return desc;
   }

   D3D12_DEPTH_STENCIL_DESC defaultDepth(void)
   {
      D3D12_DEPTH_STENCIL_DESC desc {};
      desc.DepthEnable    = TRUE;
      desc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
      desc.DepthFunc      = D3D12_COMPARISON_FUNC_LESS;

      return desc;
   }
}


// -----------------------------------------------------------------------------
// OPsoBuilder Implementation
// -----------------------------------------------------------------------------
OPsoBuilder::OPsoBuilder()
{
   m_desc.RasterizerState     = defaultRasterizer();
   m_desc.BlendState          = defaultBlend();
   m_desc.DepthStencilState   = defaultDepth();
   m_desc.SampleMask          = UINT_MAX;
   m_desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
   m_desc.SampleDesc.Count    = 1;
}
// -----------------------------------------------------------------------------
OPsoBuilder& OPsoBuilder::rootSignature(ID3D12RootSignature* rootSignature)
{
   m_desc.pRootSignature = rootSignature;
   return *this;
}
// -----------------------------------------------------------------------------
OPsoBuilder& OPsoBuilder::vertexShader(const void* bytecode, std::size_t bytes)
{
   m_desc.VS = {bytecode, bytes};
   return *this;
}
// -----------------------------------------------------------------------------
OPsoBuilder& OPsoBuilder::pixelShader(const void* bytecode, std::size_t bytes)
{
   m_desc.PS = {bytecode, bytes};
   return *this;
}
// -----------------------------------------------------------------------------
OPsoBuilder& OPsoBuilder::inputLayout(const D3D12_INPUT_ELEMENT_DESC* elements, UINT count)
{
   m_desc.InputLayout = {elements, count};
   return *this;
}
// -----------------------------------------------------------------------------
OPsoBuilder& OPsoBuilder::renderTarget(DXGI_FORMAT format)
{
   return renderTargets(&format, 1);
}
// -----------------------------------------------------------------------------
OPsoBuilder& OPsoBuilder::renderTargets(const DXGI_FORMAT* formats, UINT count)
{
   if (count > D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT)
      count = D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT;

   m_desc.NumRenderTargets = count;
   for (UINT i = 0; i < count; ++i)
      m_desc.RTVFormats[i] = formats[i];

   return *this;
}
// -----------------------------------------------------------------------------
OPsoBuilder& OPsoBuilder::noRenderTargets(void)
{
   m_desc.NumRenderTargets = 0;
   return *this;
}
// -----------------------------------------------------------------------------
OPsoBuilder& OPsoBuilder::depthStencil(DXGI_FORMAT format)
{
   m_desc.DSVFormat = format;
   return *this;
}
// -----------------------------------------------------------------------------
OPsoBuilder& OPsoBuilder::depthBias(int constant, float slopeScaled, float clamp)
{
   m_desc.RasterizerState.DepthBias            = constant;
   m_desc.RasterizerState.SlopeScaledDepthBias = slopeScaled;
   m_desc.RasterizerState.DepthBiasClamp       = clamp;
   return *this;
}
// -----------------------------------------------------------------------------
OPsoBuilder& OPsoBuilder::disableDepth(void)
{
   m_desc.DepthStencilState.DepthEnable = FALSE;
   m_desc.DSVFormat                     = DXGI_FORMAT_UNKNOWN;
   return *this;
}
// -----------------------------------------------------------------------------
OPsoBuilder& OPsoBuilder::cullMode(D3D12_CULL_MODE mode)
{
   m_desc.RasterizerState.CullMode = mode;
   return *this;
}
// -----------------------------------------------------------------------------
OPsoBuilder& OPsoBuilder::sampleCount(UINT count)
{
   m_desc.SampleDesc.Count = count;
   return *this;
}
// -----------------------------------------------------------------------------
OPsoBuilder& OPsoBuilder::fillMode(D3D12_FILL_MODE mode)
{
   m_desc.RasterizerState.FillMode = mode;
   return *this;
}
// -----------------------------------------------------------------------------
OPsoBuilder& OPsoBuilder::primitiveTopologyType(D3D12_PRIMITIVE_TOPOLOGY_TYPE type)
{
   m_desc.PrimitiveTopologyType = type;
   return *this;
}
// -----------------------------------------------------------------------------
OPsoBuilder& OPsoBuilder::alphaBlend(void)
{
   D3D12_RENDER_TARGET_BLEND_DESC& rt = m_desc.BlendState.RenderTarget[0];
   rt.BlendEnable    = TRUE;
   rt.SrcBlend       = D3D12_BLEND_SRC_ALPHA;
   rt.DestBlend      = D3D12_BLEND_INV_SRC_ALPHA;
   rt.BlendOp        = D3D12_BLEND_OP_ADD;
   rt.SrcBlendAlpha  = D3D12_BLEND_ONE;
   rt.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
   rt.BlendOpAlpha   = D3D12_BLEND_OP_ADD;

   return *this;
}
// -----------------------------------------------------------------------------
winrt::com_ptr<ID3D12PipelineState> OPsoBuilder::build(ID3D12Device* device) const
{
   winrt::com_ptr<ID3D12PipelineState> pipeline;
   winrt::check_hresult(device->CreateGraphicsPipelineState(&m_desc, IID_PPV_ARGS(pipeline.put())));

   return pipeline;
}
// -----------------------------------------------------------------------------
