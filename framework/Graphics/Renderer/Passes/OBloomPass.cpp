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
#include "OBloomPass.hpp"

#include "framework/Graphics/Renderer/OPassContext.hpp"
#include "framework/Graphics/Renderer/RenderTargets.hpp"
#include "framework/Graphics/D3D12/OD3D12Context.hpp"
#include "framework/Graphics/D3D12/OFrameDescriptorRing.hpp"
#include "framework/Graphics/D3D12/ORenderTargetPool.hpp"
#include "framework/Graphics/D3D12/ORenderTarget.hpp"
#include "framework/Graphics/D3D12/ORootSigBuilder.hpp"
#include "framework/Graphics/D3D12/OPsoBuilder.hpp"

#include "FullscreenVS.h"
#include "BloomBrightPS.h"
#include "BloomBlurPS.h"

#include <DirectXMath.h>

using namespace anka::Graphics::Renderer;
using namespace anka::Graphics::D3D12;
using namespace DirectX;


namespace
{
   constexpr float k_threshold {1.0f};    // bloom the radiance above 1.0 (HDR highlights)
   constexpr int   k_iterations {2};      // separable-blur ping-pong passes
}


// -----------------------------------------------------------------------------
// OBloomPass::Impl Definition
// -----------------------------------------------------------------------------
struct OBloomPass::Impl
{
   bool m_enabled {true};
   bool m_ready {false};

   ID3D12Device* m_device {nullptr};

   winrt::com_ptr<ID3D12RootSignature> m_rootSignature;
   winrt::com_ptr<ID3D12PipelineState> m_bright;
   winrt::com_ptr<ID3D12PipelineState> m_blur;

   bool build(OPassContext& context)
   {
      if (m_ready)
         return true;

      m_device = context.ctx->device();
      createRootSignature();
      m_bright = createPipeline(g_BloomBrightPS, sizeof(g_BloomBrightPS));
      m_blur   = createPipeline(g_BloomBlurPS, sizeof(g_BloomBlurPS));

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

   // b0 root constants (threshold / blur params), t0 source, s0 linear-clamp.
   void createRootSignature(void)
   {
      ORootSigBuilder builder;
      builder.addRootConstants(0, 4, D3D12_SHADER_VISIBILITY_PIXEL)
             .addSrvTable(0, 1, D3D12_SHADER_VISIBILITY_PIXEL)
             .addStaticSampler(linearClamp());

      m_rootSignature = builder.build(m_device);
   }

   winrt::com_ptr<ID3D12PipelineState> createPipeline(const void* ps, std::size_t psBytes)
   {
      OPsoBuilder builder;
      builder.rootSignature(m_rootSignature.get())
             .vertexShader(g_FullscreenVS, sizeof(g_FullscreenVS))
             .pixelShader(ps, psBytes)
             .renderTarget(k_bloomFormat)
             .disableDepth()
             .cullMode(D3D12_CULL_MODE_NONE);

      return builder.build(m_device);
   }

   void releaseDevice(void)
   {
      m_blur = nullptr;
      m_bright = nullptr;
      m_rootSignature = nullptr;
      m_device = nullptr;
      m_ready = false;
   }

   //
   // Frame recording: bright-pass then ping-pong separable blur
   //

   void setStepInput(OPassContext& context, ID3D12PipelineState* pso, const wchar_t* srcKey, const XMFLOAT4& params)
   {
      context.cmd->SetPipelineState(pso);
      context.cmd->SetGraphicsRoot32BitConstants(0, 4, &params, 0);

      context.targets->transitionTo(context.cmd, srcKey, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
      const D3D12_CPU_DESCRIPTOR_HANDLE source = context.targets->find(srcKey)->srv;
      context.cmd->SetGraphicsRootDescriptorTable(1, context.descriptors->stage(&source, 1));
   }

   void drawInto(OPassContext& context, const wchar_t* dstKey)
   {
      context.targets->transitionTo(context.cmd, dstKey, D3D12_RESOURCE_STATE_RENDER_TARGET);
      const D3D12_CPU_DESCRIPTOR_HANDLE rtv = context.targets->find(dstKey)->rtv;

      context.cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
      context.ctx->setFullViewport();
      context.cmd->DrawInstanced(3, 1, 0, 0);
   }

   void step(OPassContext& context, ID3D12PipelineState* pso, const wchar_t* srcKey, const wchar_t* dstKey, const XMFLOAT4& params)
   {
      setStepInput(context, pso, srcKey, params);
      drawInto(context, dstKey);
   }

   void blurChain(OPassContext& context)
   {
      const float tx = context.width  > 0 ? 1.0f / static_cast<float>(context.width)  : 0.0f;
      const float ty = context.height > 0 ? 1.0f / static_cast<float>(context.height) : 0.0f;

      for (int i = 0; i < k_iterations; ++i) {
         step(context, m_blur.get(), k_bloomATarget, k_bloomBTarget, XMFLOAT4 {tx, ty, 1.0f, 0.0f});
         step(context, m_blur.get(), k_bloomBTarget, k_bloomATarget, XMFLOAT4 {tx, ty, 0.0f, 1.0f});
      }
   }

   // Bright-pass the HDR scene into bloomA, then widen it with the blur chain; the
   // result is left in bloomA for the resolve pass to add back before tone-mapping.
   void execute(OPassContext& context)
   {
      if (!m_ready)
         return;

      context.cmd->SetGraphicsRootSignature(m_rootSignature.get());
      context.cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

      step(context, m_bright.get(), k_hdrSceneTarget, k_bloomATarget, XMFLOAT4 {k_threshold, 0.0f, 0.0f, 0.0f});
      blurChain(context);
   }
};


// -----------------------------------------------------------------------------
// OBloomPass Implementation
// -----------------------------------------------------------------------------
OBloomPass::OBloomPass() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OBloomPass::~OBloomPass() noexcept = default;
// -----------------------------------------------------------------------------
const wchar_t* OBloomPass::name(void) const
{
   return L"Bloom";
}
// -----------------------------------------------------------------------------
bool OBloomPass::build(OPassContext& context)
{
   return m_pImpl->build(context);
}
// -----------------------------------------------------------------------------
void OBloomPass::onResize(OPassContext&, std::uint32_t, std::uint32_t)
{
   // Reads the shared HDR target + writes the shared bloom targets; owns nothing sized.
}
// -----------------------------------------------------------------------------
void OBloomPass::execute(OPassContext& context)
{
   m_pImpl->execute(context);
}
// -----------------------------------------------------------------------------
void OBloomPass::releaseDevice(void)
{
   m_pImpl->releaseDevice();
}
// -----------------------------------------------------------------------------
bool OBloomPass::isEnabled(void) const
{
   return m_pImpl->m_enabled;
}
// -----------------------------------------------------------------------------
void OBloomPass::setEnabled(bool enabled)
{
   m_pImpl->m_enabled = enabled;
}
// -----------------------------------------------------------------------------
