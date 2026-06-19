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
#include "OSkyboxPass.hpp"

#include "framework/Graphics/Renderer/OPassContext.hpp"
#include "framework/Graphics/Renderer/RenderView.hpp"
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
#include "SkyboxPS.h"

#include <DirectXMath.h>

#include <cstddef>
#include <cstring>

using namespace anka::Graphics::Renderer;
using namespace anka::Graphics::D3D12;
using namespace DirectX;


namespace
{
   constexpr std::uint32_t k_slotSize {256};

   // Mirrors the HLSL Skybox cbuffer.
   struct SkyboxConstants
   {
      XMFLOAT4X4 invViewProj;
      XMFLOAT4   cameraPos;
   };
}


// -----------------------------------------------------------------------------
// OSkyboxPass::Impl Definition
// -----------------------------------------------------------------------------
struct OSkyboxPass::Impl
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

   // b0 constants, t0 environment cube + t1 depth, s0 linear-clamp (cube), s1 point (depth).
   void createRootSignature(void)
   {
      ORootSigBuilder builder;
      builder.addCbv(0, D3D12_SHADER_VISIBILITY_PIXEL)
             .addSrvTable(0, 2, D3D12_SHADER_VISIBILITY_PIXEL)
             .addStaticSampler(sampler(0, D3D12_FILTER_MIN_MAG_MIP_LINEAR))
             .addStaticSampler(sampler(1, D3D12_FILTER_MIN_MAG_MIP_POINT));

      m_rootSignature = builder.build(m_device);
   }

   void createPipeline(void)
   {
      OPsoBuilder builder;
      builder.rootSignature(m_rootSignature.get())
             .vertexShader(g_FullscreenVS, sizeof(g_FullscreenVS))
             .pixelShader(g_SkyboxPS, sizeof(g_SkyboxPS))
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
   // Per-frame constants + inputs
   //

   void bindConstants(OPassContext& context)
   {
      const RenderView& view = *context.view;
      SkyboxConstants constants {};
      XMStoreFloat4x4(&constants.invViewProj, XMMatrixTranspose(XMMatrixInverse(nullptr, XMLoadFloat4x4(&view.viewProj))));
      constants.cameraPos = view.cameraPos;

      std::byte* slot = m_cbMapped + static_cast<std::size_t>(context.frameIndex) * k_slotSize;
      std::memcpy(slot, &constants, sizeof(SkyboxConstants));
      context.cmd->SetGraphicsRootConstantBufferView(0, m_cb->GetGPUVirtualAddress() + static_cast<std::uint64_t>(context.frameIndex) * k_slotSize);
   }

   void bindInputs(OPassContext& context)
   {
      const D3D12_CPU_DESCRIPTOR_HANDLE sources[2] {
         context.ibl->environmentSrv(),
         context.ctx->depthSrv()};

      context.cmd->SetGraphicsRootDescriptorTable(1, context.descriptors->stage(sources, 2));
   }

   // Fill the background of the HDR scene with the environment; geometry pixels are
   // discarded in the shader. Reads the env cube (already PIXEL_SHADER_RESOURCE from the
   // bake) + depth (left PIXEL_SHADER_RESOURCE by the lighting pass); writes hdrScene.
   void execute(OPassContext& context)
   {
      if (!m_ready || context.ibl == nullptr)
         return;

      if (!context.view->showSkybox)
         return;   // grid/lighting already filled the background (a neutral gray) -- leave it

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
// OSkyboxPass Implementation
// -----------------------------------------------------------------------------
OSkyboxPass::OSkyboxPass() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OSkyboxPass::~OSkyboxPass() noexcept = default;
// -----------------------------------------------------------------------------
const wchar_t* OSkyboxPass::name(void) const
{
   return L"Skybox";
}
// -----------------------------------------------------------------------------
bool OSkyboxPass::build(OPassContext& context)
{
   return m_pImpl->build(context);
}
// -----------------------------------------------------------------------------
void OSkyboxPass::onResize(OPassContext&, std::uint32_t, std::uint32_t)
{
   // Fullscreen pass over shared targets + the size-independent env cube; nothing sized.
}
// -----------------------------------------------------------------------------
void OSkyboxPass::execute(OPassContext& context)
{
   m_pImpl->execute(context);
}
// -----------------------------------------------------------------------------
void OSkyboxPass::releaseDevice(void)
{
   m_pImpl->releaseDevice();
}
// -----------------------------------------------------------------------------
bool OSkyboxPass::isEnabled(void) const
{
   return m_pImpl->m_enabled;
}
// -----------------------------------------------------------------------------
void OSkyboxPass::setEnabled(bool enabled)
{
   m_pImpl->m_enabled = enabled;
}
// -----------------------------------------------------------------------------
