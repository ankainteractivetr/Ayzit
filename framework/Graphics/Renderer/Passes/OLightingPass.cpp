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
#include "OLightingPass.hpp"

#include "framework/Graphics/Renderer/OPassContext.hpp"
#include "framework/Graphics/Renderer/RenderView.hpp"
#include "framework/Graphics/Renderer/LightSet.hpp"
#include "framework/Graphics/Renderer/RenderTargets.hpp"
#include "framework/Graphics/Renderer/OIblBaker.hpp"
#include "framework/Graphics/D3D12/OD3D12Context.hpp"
#include "framework/Graphics/D3D12/OFrameDescriptorRing.hpp"
#include "framework/Graphics/D3D12/ORenderTargetPool.hpp"
#include "framework/Graphics/D3D12/ORenderTarget.hpp"
#include "framework/Graphics/D3D12/D3D12Common.hpp"
#include "framework/Graphics/D3D12/ORootSigBuilder.hpp"
#include "framework/Graphics/D3D12/OPsoBuilder.hpp"

#include "FullscreenVS.h"
#include "LightingPS.h"

#include <DirectXMath.h>

#include <cmath>
#include <cstddef>
#include <cstring>

using namespace anka::Graphics::Renderer;
using namespace anka::Graphics::D3D12;
using namespace DirectX;


namespace
{
   // 512-byte slot: the CB now carries three matrices (inv-view-proj + the two lights'
   // view-projections), which overruns 256; the slot offset must stay 256-aligned.
   constexpr std::uint32_t k_slotSize {512};
   // albedoAO, normalRough, emissiveMetal, depth, ssao, irradiance cube, environment cube,
   // camera-light shadow, sun shadow
   constexpr std::uint32_t k_inputSrvCount {9};

   // Mirrors the HLSL Lighting cbuffer (field order + 16-byte packing must match exactly).
   struct LightingConstants
   {
      XMFLOAT4X4 invViewProj;
      XMFLOAT4X4 sunViewProj;   // world -> sun clip (orthographic), sun-shadow PCF
      XMFLOAT4X4 spotViewProj;  // world -> spot clip (perspective), spot-shadow PCF
      XMFLOAT4   cameraPos;
      XMFLOAT4   sunDir;        // toward the fixed sun, world space
      XMFLOAT4   sunColor;      // rgb color, a = intensity
      XMFLOAT4   spotPos;       // camera-spot position (the eye, offset off-axis into a key light)
      XMFLOAT4   spotDir;       // camera-spot axis (camera forward), world space
      XMFLOAT4   spotColor;     // rgb color, a = intensity
      XMFLOAT4   spotParams;    // x cosInner, y cosOuter, z range, w refDist
      XMUINT4    modeParams;    // x shading mode (0 lit, 1 unlit, 2 lighting-only)
   };
}


// -----------------------------------------------------------------------------
// OLightingPass::Impl Definition
// -----------------------------------------------------------------------------
struct OLightingPass::Impl
{
   bool m_enabled {true};
   bool m_ready {false};

   ID3D12Device* m_device {nullptr};

   winrt::com_ptr<ID3D12RootSignature> m_rootSignature;
   winrt::com_ptr<ID3D12PipelineState> m_pipeline;

   winrt::com_ptr<ID3D12Resource> m_cb;
   std::byte*                     m_cbMapped {nullptr};

   //
   // Build
   //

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

   D3D12_STATIC_SAMPLER_DESC sampler(std::uint32_t reg, D3D12_FILTER filter) const
   {
      D3D12_STATIC_SAMPLER_DESC desc {};
      desc.Filter           = filter;
      desc.AddressU         = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
      desc.AddressV         = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
      desc.AddressW         = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
      desc.MaxLOD           = D3D12_FLOAT32_MAX;
      desc.ShaderRegister   = reg;
      desc.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

      return desc;
   }

   // b0 lighting constants, t0..t6 G-buffer + depth + SSAO + IBL cubes (pixel),
   // s0 point-clamp (G-buffer reads), s1 linear-clamp (cube reads).
   void createRootSignature(void)
   {
      ORootSigBuilder builder;
      builder.addCbv(0, D3D12_SHADER_VISIBILITY_PIXEL)
             .addSrvTable(0, k_inputSrvCount, D3D12_SHADER_VISIBILITY_PIXEL)
             .addStaticSampler(sampler(0, D3D12_FILTER_MIN_MAG_MIP_POINT))
             .addStaticSampler(sampler(1, D3D12_FILTER_MIN_MAG_MIP_LINEAR));

      m_rootSignature = builder.build(m_device);
   }

   void createPipeline(void)
   {
      OPsoBuilder builder;
      builder.rootSignature(m_rootSignature.get())
             .vertexShader(g_FullscreenVS, sizeof(g_FullscreenVS))
             .pixelShader(g_LightingPS, sizeof(g_LightingPS))
             .renderTarget(k_hdrSceneFormat)
             .disableDepth()
             .cullMode(D3D12_CULL_MODE_NONE);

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
   // Per-frame constants
   //

   LightingConstants makeConstants(const OPassContext& context) const
   {
      LightingConstants constants {};
      fillMatrices(constants, context);
      fillLights(constants, context);

      return constants;
   }

   void fillMatrices(LightingConstants& c, const OPassContext& context) const
   {
      XMStoreFloat4x4(&c.invViewProj, XMMatrixTranspose(XMMatrixInverse(nullptr, XMLoadFloat4x4(&context.view->viewProj))));
      XMStoreFloat4x4(&c.sunViewProj, XMMatrixTranspose(XMLoadFloat4x4(&context.sunShadowViewProj)));
      XMStoreFloat4x4(&c.spotViewProj, XMMatrixTranspose(XMLoadFloat4x4(&context.cameraShadowViewProj)));
   }

   void fillLights(LightingConstants& c, const OPassContext& context) const
   {
      const RenderView& view = *context.view;
      const LightSet& lights = *context.lights;
      c.cameraPos  = view.cameraPos;
      c.sunDir     = view.sunDir;
      c.sunColor   = lights.sunColor;
      c.spotPos    = view.spotPos;
      c.spotDir    = view.cameraSpotDir;
      c.spotColor  = lights.spotColor;
      c.spotParams = {std::cos(lights.spotInnerAngle), std::cos(lights.spotOuterAngle), view.cameraSpotRange, view.cameraSpotRefDist};
      c.modeParams = {view.shadingMode, 0u, 0u, 0u};
   }

   void bindConstants(OPassContext& context)
   {
      const LightingConstants constants = makeConstants(context);
      std::byte* slot = m_cbMapped + static_cast<std::size_t>(context.frameIndex) * k_slotSize;
      std::memcpy(slot, &constants, sizeof(LightingConstants));

      context.cmd->SetGraphicsRootConstantBufferView(0, m_cb->GetGPUVirtualAddress() + static_cast<std::uint64_t>(context.frameIndex) * k_slotSize);
   }

   //
   // Inputs: the G-buffer + depth, transitioned to shader-resource and staged
   //

   void transitionInputs(OPassContext& context)
   {
      context.targets->transitionTo(context.cmd, k_gAlbedoAoTarget, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
      context.targets->transitionTo(context.cmd, k_gNormalRoughTarget, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
      context.targets->transitionTo(context.cmd, k_gEmissiveMetalTarget, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
      context.targets->transitionTo(context.cmd, k_ssaoBlurTarget, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
      context.ctx->transitionDepth(context.cmd, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
   }

   void bindInputs(OPassContext& context)
   {
      const D3D12_CPU_DESCRIPTOR_HANDLE sources[k_inputSrvCount] {
         context.targets->find(k_gAlbedoAoTarget)->srv,
         context.targets->find(k_gNormalRoughTarget)->srv,
         context.targets->find(k_gEmissiveMetalTarget)->srv,
         context.ctx->depthSrv(),
         context.targets->find(k_ssaoBlurTarget)->srv,
         context.ibl->irradianceSrv(),
         context.ibl->environmentSrv(),
         context.cameraShadowSrv,
         context.sunShadowSrv};

      const D3D12_GPU_DESCRIPTOR_HANDLE table = context.descriptors->stage(sources, k_inputSrvCount);
      context.cmd->SetGraphicsRootDescriptorTable(1, table);
   }

   //
   // Frame recording
   //

   void execute(OPassContext& context)
   {
      if (!m_ready)
         return;

      ID3D12GraphicsCommandList* cmd = context.cmd;
      cmd->SetGraphicsRootSignature(m_rootSignature.get());
      cmd->SetPipelineState(m_pipeline.get());
      cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

      transitionInputs(context);
      context.targets->transitionTo(cmd, k_hdrSceneTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
      bindConstants(context);
      bindInputs(context);

      const D3D12_CPU_DESCRIPTOR_HANDLE rtv = context.targets->find(k_hdrSceneTarget)->rtv;
      cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
      context.ctx->setFullViewport();
      cmd->DrawInstanced(3, 1, 0, 0);   // writes linear HDR; fullscreen covers every pixel
   }
};


// -----------------------------------------------------------------------------
// OLightingPass Implementation
// -----------------------------------------------------------------------------
OLightingPass::OLightingPass() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OLightingPass::~OLightingPass() noexcept = default;
// -----------------------------------------------------------------------------
const wchar_t* OLightingPass::name(void) const
{
   return L"Lighting";
}
// -----------------------------------------------------------------------------
bool OLightingPass::build(OPassContext& context)
{
   return m_pImpl->build(context);
}
// -----------------------------------------------------------------------------
void OLightingPass::onResize(OPassContext&, std::uint32_t, std::uint32_t)
{
   // Fullscreen pass over the shared targets; owns no size-dependent resources.
}
// -----------------------------------------------------------------------------
void OLightingPass::execute(OPassContext& context)
{
   m_pImpl->execute(context);
}
// -----------------------------------------------------------------------------
void OLightingPass::releaseDevice(void)
{
   m_pImpl->releaseDevice();
}
// -----------------------------------------------------------------------------
bool OLightingPass::isEnabled(void) const
{
   return m_pImpl->m_enabled;
}
// -----------------------------------------------------------------------------
void OLightingPass::setEnabled(bool enabled)
{
   m_pImpl->m_enabled = enabled;
}
// -----------------------------------------------------------------------------
