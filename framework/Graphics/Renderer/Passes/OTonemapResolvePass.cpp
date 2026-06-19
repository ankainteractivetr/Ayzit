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
#include "OTonemapResolvePass.hpp"

#include "framework/Graphics/Renderer/OPassContext.hpp"
#include "framework/Graphics/Renderer/RenderTargets.hpp"
#include "framework/Graphics/D3D12/OD3D12Context.hpp"
#include "framework/Graphics/D3D12/OFrameDescriptorRing.hpp"
#include "framework/Graphics/D3D12/ORenderTargetPool.hpp"
#include "framework/Graphics/D3D12/ORenderTarget.hpp"
#include "framework/Graphics/D3D12/D3D12Common.hpp"
#include "framework/Graphics/D3D12/ORootSigBuilder.hpp"
#include "framework/Graphics/D3D12/OPsoBuilder.hpp"

#include "FullscreenVS.h"
#include "TonemapResolvePS.h"

#include <DirectXMath.h>

#include <cstddef>
#include <cstring>

using namespace anka::Graphics::Renderer;
using namespace anka::Graphics::D3D12;
using namespace DirectX;


namespace
{
   constexpr std::uint32_t k_slotSize {256};
   constexpr float         k_exposure {1.0f};
   constexpr float         k_bloomIntensity {0.6f};

   // Mirrors the HLSL Resolve cbuffer: xy = 1/viewport texel size, z = exposure,
   // w = bloom intensity.
   struct ResolveConstants
   {
      XMFLOAT4 params;
   };
}


// -----------------------------------------------------------------------------
// OTonemapResolvePass::Impl Definition
// -----------------------------------------------------------------------------
struct OTonemapResolvePass::Impl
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
      createPipeline(*context.ctx);
      createConstantBuffer();

      m_ready = true;
      return true;
   }

   D3D12_STATIC_SAMPLER_DESC linearClamp(void) const
   {
      D3D12_STATIC_SAMPLER_DESC sampler {};
      sampler.Filter           = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
      sampler.AddressU         = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
      sampler.AddressV         = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
      sampler.AddressW         = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
      sampler.MaxLOD           = D3D12_FLOAT32_MAX;
      sampler.ShaderRegister   = 0;
      sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

      return sampler;
   }

   void createRootSignature(void)
   {
      ORootSigBuilder builder;
      builder.addCbv(0, D3D12_SHADER_VISIBILITY_PIXEL)
             .addSrvTable(0, 2, D3D12_SHADER_VISIBILITY_PIXEL)   // t0 HDR scene, t1 bloom
             .addStaticSampler(linearClamp());

      m_rootSignature = builder.build(m_device);
   }

   void createPipeline(OD3D12Context& context)
   {
      OPsoBuilder builder;
      builder.rootSignature(m_rootSignature.get())
             .vertexShader(g_FullscreenVS, sizeof(g_FullscreenVS))
             .pixelShader(g_TonemapResolvePS, sizeof(g_TonemapResolvePS))
             .renderTarget(context.backBufferFormat())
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
   // Per-frame constants + inputs
   //

   ResolveConstants makeConstants(const OPassContext& context) const
   {
      const float rcpW = context.width > 0 ? 1.0f / static_cast<float>(context.width) : 0.0f;
      const float rcpH = context.height > 0 ? 1.0f / static_cast<float>(context.height) : 0.0f;

      ResolveConstants constants {};
      constants.params = {rcpW, rcpH, k_exposure, k_bloomIntensity};
      return constants;
   }

   void bindConstants(OPassContext& context)
   {
      const ResolveConstants constants = makeConstants(context);
      std::byte* slot = m_cbMapped + static_cast<std::size_t>(context.frameIndex) * k_slotSize;
      std::memcpy(slot, &constants, sizeof(ResolveConstants));

      const std::uint64_t offset = static_cast<std::uint64_t>(context.frameIndex) * k_slotSize;
      context.cmd->SetGraphicsRootConstantBufferView(0, m_cb->GetGPUVirtualAddress() + offset);
   }

   void bindInputs(OPassContext& context)
   {
      context.targets->transitionTo(context.cmd, k_hdrSceneTarget, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
      context.targets->transitionTo(context.cmd, k_bloomATarget, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

      const D3D12_CPU_DESCRIPTOR_HANDLE sources[2] {
         context.targets->find(k_hdrSceneTarget)->srv,
         context.targets->find(k_bloomATarget)->srv};
      context.cmd->SetGraphicsRootDescriptorTable(1, context.descriptors->stage(sources, 2));
   }

   void execute(OPassContext& context)
   {
      if (!m_ready)
         return;

      ID3D12GraphicsCommandList* cmd = context.cmd;
      cmd->SetGraphicsRootSignature(m_rootSignature.get());
      cmd->SetPipelineState(m_pipeline.get());
      cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

      bindConstants(context);
      bindInputs(context);

      const D3D12_CPU_DESCRIPTOR_HANDLE rtv = context.backBufferRtv;   // left in RENDER_TARGET
      cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
      context.ctx->setFullViewport();
      cmd->DrawInstanced(3, 1, 0, 0);
   }
};


// -----------------------------------------------------------------------------
// OTonemapResolvePass Implementation
// -----------------------------------------------------------------------------
OTonemapResolvePass::OTonemapResolvePass() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OTonemapResolvePass::~OTonemapResolvePass() noexcept = default;
// -----------------------------------------------------------------------------
const wchar_t* OTonemapResolvePass::name(void) const
{
   return L"TonemapResolve";
}
// -----------------------------------------------------------------------------
bool OTonemapResolvePass::build(OPassContext& context)
{
   return m_pImpl->build(context);
}
// -----------------------------------------------------------------------------
void OTonemapResolvePass::onResize(OPassContext&, std::uint32_t, std::uint32_t)
{
   // Reads the shared HDR target + writes the ring slot; owns no size-dependent resource.
}
// -----------------------------------------------------------------------------
void OTonemapResolvePass::execute(OPassContext& context)
{
   m_pImpl->execute(context);
}
// -----------------------------------------------------------------------------
void OTonemapResolvePass::releaseDevice(void)
{
   m_pImpl->releaseDevice();
}
// -----------------------------------------------------------------------------
bool OTonemapResolvePass::isEnabled(void) const
{
   return m_pImpl->m_enabled;
}
// -----------------------------------------------------------------------------
void OTonemapResolvePass::setEnabled(bool enabled)
{
   m_pImpl->m_enabled = enabled;
}
// -----------------------------------------------------------------------------
