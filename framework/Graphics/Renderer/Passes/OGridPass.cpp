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
#include "OGridPass.hpp"

#include "framework/Graphics/Renderer/OPassContext.hpp"
#include "framework/Graphics/Renderer/RenderView.hpp"
#include "framework/Graphics/Renderer/LightSet.hpp"
#include "framework/Graphics/Renderer/RenderTargets.hpp"
#include "framework/Graphics/D3D12/OD3D12Context.hpp"
#include "framework/Graphics/D3D12/OFrameDescriptorRing.hpp"
#include "framework/Graphics/D3D12/ORenderTargetPool.hpp"
#include "framework/Graphics/D3D12/ORenderTarget.hpp"
#include "framework/Graphics/D3D12/D3D12Common.hpp"
#include "framework/Graphics/D3D12/ORootSigBuilder.hpp"
#include "framework/Graphics/D3D12/OPsoBuilder.hpp"

#include "FullscreenVS.h"
#include "GridPS.h"

#include <DirectXMath.h>

#include <algorithm>
#include <cstddef>
#include <cstring>

using namespace anka::Graphics::Renderer;
using namespace anka::Graphics::D3D12;
using namespace DirectX;


namespace
{
   constexpr std::uint32_t k_slotSize {256};
   constexpr std::uint32_t k_inputSrvCount {3};   // depth + the two shadow maps

   constexpr float k_cellFraction {0.10f};   // cell size as a fraction of the model radius
   constexpr float k_fadeFactor   {18.0f};   // fade distance = radius * this, so the visible grid spans ~this many
                                             // model-widths -- a floor ≈18x the model's width, per request
   constexpr float k_majorEvery   {10.0f};   // a brighter line every N cells

   // Mirrors the HLSL Grid cbuffer (field order + 16-byte packing must match exactly).
   struct GridConstants
   {
      XMFLOAT4X4 invViewProj;
      XMFLOAT4X4 sunViewProj;     // world -> sun clip (orthographic)
      XMFLOAT4X4 cameraViewProj;  // world -> spot clip (perspective)
      XMFLOAT4   spotPos;         // xyz camera/spot pos, w spot intensity
      XMFLOAT4   sunDir;          // xyz sun direction, w sun intensity
      XMFLOAT4   gridParams;      // x groundY, y cellSize, z fadeDistance, w majorEvery
   };
}


// -----------------------------------------------------------------------------
// OGridPass::Impl Definition
// -----------------------------------------------------------------------------
struct OGridPass::Impl
{
   bool m_enabled {true};
   bool m_ready {false};

   ID3D12Device* m_device {nullptr};

   winrt::com_ptr<ID3D12RootSignature> m_rootSignature;
   winrt::com_ptr<ID3D12PipelineState> m_pipeline;

   winrt::com_ptr<ID3D12Resource> m_cb;
   std::byte*                     m_cbMapped {nullptr};

   bool build(OPassContext& context)
   {
      if (m_ready)
         return true;

      m_device = context.ctx->device();
      createRootSignature();
      createPipeline();
      createConstantBuffer();

      m_ready = true;
      return true;
   }

   D3D12_STATIC_SAMPLER_DESC pointSampler(void) const
   {
      D3D12_STATIC_SAMPLER_DESC desc {};
      desc.Filter           = D3D12_FILTER_MIN_MAG_MIP_POINT;
      desc.AddressU         = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
      desc.AddressV         = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
      desc.AddressW         = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
      desc.MaxLOD           = D3D12_FLOAT32_MAX;
      desc.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

      return desc;
   }

   // b0 grid constants, t0 depth + t1 camera shadow + t2 sun shadow, s0 point-clamp.
   void createRootSignature(void)
   {
      ORootSigBuilder builder;
      builder.addCbv(0, D3D12_SHADER_VISIBILITY_PIXEL)
             .addSrvTable(0, k_inputSrvCount, D3D12_SHADER_VISIBILITY_PIXEL)
             .addStaticSampler(pointSampler());

      m_rootSignature = builder.build(m_device);
   }

   // Alpha-blended onto the HDR scene (the floor fades into the sky), no depth -- the
   // model occlusion is a manual depth-SRV compare in the shader (the skybox recipe).
   void createPipeline(void)
   {
      OPsoBuilder builder;
      builder.rootSignature(m_rootSignature.get())
             .vertexShader(g_FullscreenVS, sizeof(g_FullscreenVS))
             .pixelShader(g_GridPS, sizeof(g_GridPS))
             .renderTarget(k_hdrSceneFormat)
             .disableDepth()
             .cullMode(D3D12_CULL_MODE_NONE)
             .alphaBlend();

      m_pipeline = builder.build(m_device);
   }

   void createConstantBuffer(void)
   {
      const D3D12_HEAP_PROPERTIES heap = heapProperties(D3D12_HEAP_TYPE_UPLOAD);
      const D3D12_RESOURCE_DESC   desc = bufferDescription(static_cast<std::uint64_t>(k_slotSize) * OD3D12Context::k_frameCount);

      winrt::check_hresult(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
         D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(m_cb.put())));

      const D3D12_RANGE noRead {0, 0};
      winrt::check_hresult(m_cb->Map(0, &noRead, reinterpret_cast<void**>(&m_cbMapped)));
   }

   void releaseDevice(void)
   {
      if (m_cb && m_cbMapped)
         m_cb->Unmap(0, nullptr);

      m_cbMapped = nullptr;
      m_cb = nullptr;
      m_pipeline = nullptr;
      m_rootSignature = nullptr;
      m_device = nullptr;
      m_ready = false;
   }

   //
   // Per-frame constants + inputs
   //

   GridConstants makeConstants(const OPassContext& context) const
   {
      GridConstants constants {};
      fillMatrices(constants, context);
      fillParams(constants, context);

      return constants;
   }

   void fillMatrices(GridConstants& c, const OPassContext& context) const
   {
      XMStoreFloat4x4(&c.invViewProj, XMMatrixTranspose(XMMatrixInverse(nullptr, XMLoadFloat4x4(&context.view->viewProj))));
      XMStoreFloat4x4(&c.sunViewProj, XMMatrixTranspose(XMLoadFloat4x4(&context.sunShadowViewProj)));
      XMStoreFloat4x4(&c.cameraViewProj, XMMatrixTranspose(XMLoadFloat4x4(&context.cameraShadowViewProj)));
   }

   // spotPos carries the spot intensity in .w, sunDir the sun intensity in .w -- the
   // floor shadow weights each light by its own illuminance (see GridPS floorShadow).
   void fillParams(GridConstants& c, const OPassContext& context) const
   {
      const RenderView& view = *context.view;
      const LightSet& lights = *context.lights;
      const float cell = (std::max)(view.gridScale * k_cellFraction, 0.001f);

      c.spotPos    = {view.spotPos.x, view.spotPos.y, view.spotPos.z, lights.spotColor.w};
      c.sunDir     = {view.sunDir.x, view.sunDir.y, view.sunDir.z, lights.sunColor.w};
      c.gridParams = {view.groundY, cell, view.gridScale * k_fadeFactor, k_majorEvery};
   }

   void bindConstants(OPassContext& context)
   {
      const GridConstants constants = makeConstants(context);
      std::byte* slot = m_cbMapped + static_cast<std::size_t>(context.frameIndex) * k_slotSize;
      std::memcpy(slot, &constants, sizeof(GridConstants));

      context.cmd->SetGraphicsRootConstantBufferView(0, m_cb->GetGPUVirtualAddress() + static_cast<std::uint64_t>(context.frameIndex) * k_slotSize);
   }

   void bindInputs(OPassContext& context)
   {
      const D3D12_CPU_DESCRIPTOR_HANDLE sources[k_inputSrvCount] {
         context.ctx->depthSrv(),
         context.cameraShadowSrv,
         context.sunShadowSrv};

      context.cmd->SetGraphicsRootDescriptorTable(1, context.descriptors->stage(sources, k_inputSrvCount));
   }

   // Composite the grid over the HDR scene. Depth + the shadow map are already
   // PIXEL_SHADER_RESOURCE (lighting/G-buffer left them so); the HDR target is already
   // RENDER_TARGET from the lighting/skybox passes. Honors the view's showGrid toggle.
   void execute(OPassContext& context)
   {
      if (!m_ready || !context.view->showGrid)
         return;

      ID3D12GraphicsCommandList* cmd = context.cmd;
      cmd->SetGraphicsRootSignature(m_rootSignature.get());
      cmd->SetPipelineState(m_pipeline.get());
      cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

      context.targets->transitionTo(cmd, k_hdrSceneTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
      bindConstants(context);
      bindInputs(context);

      const D3D12_CPU_DESCRIPTOR_HANDLE rtv = context.targets->find(k_hdrSceneTarget)->rtv;
      cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
      context.ctx->setFullViewport();
      cmd->DrawInstanced(3, 1, 0, 0);
   }
};


// -----------------------------------------------------------------------------
// OGridPass Implementation
// -----------------------------------------------------------------------------
OGridPass::OGridPass() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OGridPass::~OGridPass() noexcept = default;
// -----------------------------------------------------------------------------
const wchar_t* OGridPass::name(void) const
{
   return L"Grid";
}
// -----------------------------------------------------------------------------
bool OGridPass::build(OPassContext& context)
{
   return m_pImpl->build(context);
}
// -----------------------------------------------------------------------------
void OGridPass::onResize(OPassContext&, std::uint32_t, std::uint32_t)
{
   // Fullscreen pass over shared targets; owns no size-dependent resources.
}
// -----------------------------------------------------------------------------
void OGridPass::execute(OPassContext& context)
{
   m_pImpl->execute(context);
}
// -----------------------------------------------------------------------------
void OGridPass::releaseDevice(void)
{
   m_pImpl->releaseDevice();
}
// -----------------------------------------------------------------------------
bool OGridPass::isEnabled(void) const
{
   return m_pImpl->m_enabled;
}
// -----------------------------------------------------------------------------
void OGridPass::setEnabled(bool enabled)
{
   m_pImpl->m_enabled = enabled;
}
// -----------------------------------------------------------------------------
