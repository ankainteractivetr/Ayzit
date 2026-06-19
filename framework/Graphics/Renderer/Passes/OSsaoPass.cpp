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
#include "OSsaoPass.hpp"

#include "framework/Graphics/Renderer/OPassContext.hpp"
#include "framework/Graphics/Renderer/RenderView.hpp"
#include "framework/Graphics/Renderer/RenderTargets.hpp"
#include "framework/Graphics/D3D12/OD3D12Context.hpp"
#include "framework/Graphics/D3D12/OFrameDescriptorRing.hpp"
#include "framework/Graphics/D3D12/ORenderTargetPool.hpp"
#include "framework/Graphics/D3D12/ORenderTarget.hpp"
#include "framework/Graphics/D3D12/D3D12Common.hpp"
#include "framework/Graphics/D3D12/ORootSigBuilder.hpp"
#include "framework/Graphics/D3D12/OPsoBuilder.hpp"

#include "FullscreenVS.h"
#include "SsaoPS.h"
#include "SsaoBlurPS.h"

#include <DirectXMath.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <random>

using namespace anka::Graphics::Renderer;
using namespace anka::Graphics::D3D12;
using namespace DirectX;


namespace
{
   constexpr std::uint32_t k_kernelSize {32};
   constexpr float         k_radiusFactor {0.05f};   // radius = factor * distance-to-camera
   constexpr float         k_bias {0.03f};           // relative bias (x radius)
   constexpr float         k_power {1.5f};
   constexpr std::uint32_t k_noiseDim {4};

   // Mirrors the HLSL Ssao cbuffer.
   struct SsaoConstants
   {
      XMFLOAT4X4 viewProj;
      XMFLOAT4X4 invViewProj;
      XMFLOAT4   cameraPos;
      XMFLOAT4   params;       // radiusFactor, bias, power, kernelSize
      XMFLOAT4   noiseScale;
      XMFLOAT4   kernel[k_kernelSize];
   };

   std::uint8_t encodeSnorm(float v)
   {
      return static_cast<std::uint8_t>((v * 0.5f + 0.5f) * 255.0f);
   }
}


// -----------------------------------------------------------------------------
// OSsaoPass::Impl Definition
// -----------------------------------------------------------------------------
struct OSsaoPass::Impl
{
   bool m_enabled {true};
   bool m_ready {false};

   ID3D12Device* m_device {nullptr};

   winrt::com_ptr<ID3D12RootSignature> m_ssaoRootSignature;
   winrt::com_ptr<ID3D12RootSignature> m_blurRootSignature;
   winrt::com_ptr<ID3D12PipelineState> m_ssaoPipeline;
   winrt::com_ptr<ID3D12PipelineState> m_blurPipeline;

   winrt::com_ptr<ID3D12Resource>       m_noise;
   winrt::com_ptr<ID3D12DescriptorHeap> m_noiseHeap;   // non-shader-visible, 1 SRV

   winrt::com_ptr<ID3D12Resource> m_cb;
   std::byte*                     m_cbMapped {nullptr};
   std::uint32_t                  m_cbStride {0};
   XMFLOAT4                       m_kernel[k_kernelSize];

   bool build(OPassContext& context)
   {
      if (m_ready)
         return true;

      m_device = context.ctx->device();
      generateKernel();
      buildNoise(*context.ctx);
      createRootSignatures();
      createPipelines();
      createConstantBuffer();

      m_ready = true;
      return true;
   }

   //
   // Kernel + noise (built once, size-independent)
   //

   void generateKernel(void)
   {
      std::mt19937 rng {1337u};
      std::uniform_real_distribution<float> dist {0.0f, 1.0f};

      for (std::uint32_t i = 0; i < k_kernelSize; ++i) {
         XMVECTOR s = XMVector3Normalize(XMVectorSet(dist(rng) * 2.0f - 1.0f, dist(rng) * 2.0f - 1.0f, dist(rng), 0.0f));
         const float t = static_cast<float>(i) / k_kernelSize;
         XMStoreFloat4(&m_kernel[i], XMVectorScale(s, dist(rng) * (0.1f + 0.9f * t * t)));
      }
   }

   void buildNoise(OD3D12Context& context)
   {
      std::mt19937 rng {7331u};
      std::uniform_real_distribution<float> dist {0.0f, 1.0f};

      std::uint8_t pixels[k_noiseDim * k_noiseDim * 4];
      for (std::uint32_t i = 0; i < k_noiseDim * k_noiseDim; ++i) {
         pixels[i * 4 + 0] = encodeSnorm(0.0f);                      // B = 0
         pixels[i * 4 + 1] = encodeSnorm(dist(rng) * 2.0f - 1.0f);   // G = y
         pixels[i * 4 + 2] = encodeSnorm(dist(rng) * 2.0f - 1.0f);   // R = x
         pixels[i * 4 + 3] = 255;
      }
      uploadNoise(context, pixels);
   }

   void uploadNoise(OD3D12Context& context, const std::uint8_t* pixels)
   {
      context.beginUpload();
      m_noise = context.createTexture(pixels, k_noiseDim, k_noiseDim, k_noiseDim * 4);
      context.endUpload();

      createNoiseSrv();
   }

   void createNoiseSrv(void)
   {
      D3D12_DESCRIPTOR_HEAP_DESC heapDesc {};
      heapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
      heapDesc.NumDescriptors = 1;
      winrt::check_hresult(m_device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(m_noiseHeap.put())));

      D3D12_SHADER_RESOURCE_VIEW_DESC srv {};
      srv.Format                  = DXGI_FORMAT_B8G8R8A8_UNORM;
      srv.ViewDimension           = D3D12_SRV_DIMENSION_TEXTURE2D;
      srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
      srv.Texture2D.MipLevels     = 1;
      m_device->CreateShaderResourceView(m_noise.get(), &srv, m_noiseHeap->GetCPUDescriptorHandleForHeapStart());
   }

   //
   // Pipelines
   //

   D3D12_STATIC_SAMPLER_DESC sampler(std::uint32_t reg, D3D12_TEXTURE_ADDRESS_MODE address) const
   {
      D3D12_STATIC_SAMPLER_DESC desc {};
      desc.Filter           = D3D12_FILTER_MIN_MAG_MIP_POINT;
      desc.AddressU         = address;
      desc.AddressV         = address;
      desc.AddressW         = address;
      desc.MaxLOD           = D3D12_FLOAT32_MAX;
      desc.ShaderRegister   = reg;
      desc.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

      return desc;
   }

   // SSAO: b0 constants, t0 depth + t1 normal + t2 noise, s0 point-clamp + s1 point-wrap.
   void createRootSignatures(void)
   {
      ORootSigBuilder ssao;
      ssao.addCbv(0, D3D12_SHADER_VISIBILITY_PIXEL)
          .addSrvTable(0, 3, D3D12_SHADER_VISIBILITY_PIXEL)
          .addStaticSampler(sampler(0, D3D12_TEXTURE_ADDRESS_MODE_CLAMP))
          .addStaticSampler(sampler(1, D3D12_TEXTURE_ADDRESS_MODE_WRAP));
      m_ssaoRootSignature = ssao.build(m_device);

      ORootSigBuilder blur;
      blur.addRootConstants(0, 4, D3D12_SHADER_VISIBILITY_PIXEL)
          .addSrvTable(0, 1, D3D12_SHADER_VISIBILITY_PIXEL)
          .addStaticSampler(sampler(0, D3D12_TEXTURE_ADDRESS_MODE_CLAMP));
      m_blurRootSignature = blur.build(m_device);
   }

   winrt::com_ptr<ID3D12PipelineState> makePipeline(ID3D12RootSignature* rs, const void* ps, std::size_t psBytes) const
   {
      OPsoBuilder builder;
      builder.rootSignature(rs)
             .vertexShader(g_FullscreenVS, sizeof(g_FullscreenVS))
             .pixelShader(ps, psBytes)
             .renderTarget(k_ssaoFormat)
             .disableDepth()
             .cullMode(D3D12_CULL_MODE_NONE);

      return builder.build(m_device);
   }

   void createPipelines(void)
   {
      m_ssaoPipeline = makePipeline(m_ssaoRootSignature.get(), g_SsaoPS, sizeof(g_SsaoPS));
      m_blurPipeline = makePipeline(m_blurRootSignature.get(), g_SsaoBlurPS, sizeof(g_SsaoBlurPS));
   }

   void createConstantBuffer(void)
   {
      m_cbStride = static_cast<std::uint32_t>(alignUp(sizeof(SsaoConstants), 256));

      const D3D12_HEAP_PROPERTIES heap = heapProperties(D3D12_HEAP_TYPE_UPLOAD);
      const D3D12_RESOURCE_DESC   desc = bufferDescription(static_cast<std::uint64_t>(m_cbStride) * OD3D12Context::k_frameCount);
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
      m_noiseHeap = nullptr;
      m_noise = nullptr;
      m_ssaoPipeline = nullptr;
      m_blurPipeline = nullptr;
      m_ssaoRootSignature = nullptr;
      m_blurRootSignature = nullptr;
      m_device = nullptr;
      m_ready = false;
   }

   //
   // Per-frame constants
   //

   SsaoConstants makeConstants(const OPassContext& context) const
   {
      const RenderView& view = *context.view;
      SsaoConstants c {};
      XMStoreFloat4x4(&c.viewProj, XMMatrixTranspose(XMLoadFloat4x4(&view.viewProj)));
      XMStoreFloat4x4(&c.invViewProj, XMMatrixTranspose(XMMatrixInverse(nullptr, XMLoadFloat4x4(&view.viewProj))));

      c.cameraPos  = view.cameraPos;
      c.params     = {k_radiusFactor, k_bias, k_power, static_cast<float>(k_kernelSize)};
      c.noiseScale = {context.width / static_cast<float>(k_noiseDim), context.height / static_cast<float>(k_noiseDim), 0.0f, 0.0f};
      std::memcpy(c.kernel, m_kernel, sizeof(m_kernel));
      return c;
   }

   void bindConstants(OPassContext& context)
   {
      const SsaoConstants constants = makeConstants(context);
      std::byte* slot = m_cbMapped + static_cast<std::size_t>(context.frameIndex) * m_cbStride;
      std::memcpy(slot, &constants, sizeof(SsaoConstants));

      const std::uint64_t offset = static_cast<std::uint64_t>(context.frameIndex) * m_cbStride;
      context.cmd->SetGraphicsRootConstantBufferView(0, m_cb->GetGPUVirtualAddress() + offset);
   }

   //
   // Frame recording: occlusion into ssaoRaw, then a box blur into ssaoBlur
   //

   void recordOcclusion(OPassContext& context)
   {
      ID3D12GraphicsCommandList* cmd = context.cmd;
      cmd->SetGraphicsRootSignature(m_ssaoRootSignature.get());
      cmd->SetPipelineState(m_ssaoPipeline.get());
      cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

      context.ctx->transitionDepth(cmd, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
      context.targets->transitionTo(cmd, k_gNormalRoughTarget, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
      bindConstants(context);
      bindOcclusionInputs(context);
      drawInto(context, k_ssaoRawTarget);
   }

   void bindOcclusionInputs(OPassContext& context)
   {
      const D3D12_CPU_DESCRIPTOR_HANDLE sources[3] {
         context.ctx->depthSrv(),
         context.targets->find(k_gNormalRoughTarget)->srv,
         m_noiseHeap->GetCPUDescriptorHandleForHeapStart()};

      context.cmd->SetGraphicsRootDescriptorTable(1, context.descriptors->stage(sources, 3));
   }

   void recordBlur(OPassContext& context)
   {
      ID3D12GraphicsCommandList* cmd = context.cmd;
      cmd->SetGraphicsRootSignature(m_blurRootSignature.get());
      cmd->SetPipelineState(m_blurPipeline.get());

      const float tx = context.width > 0 ? 1.0f / context.width : 0.0f;
      const float ty = context.height > 0 ? 1.0f / context.height : 0.0f;
      const XMFLOAT4 texel {tx, ty, 0.0f, 0.0f};
      cmd->SetGraphicsRoot32BitConstants(0, 4, &texel, 0);

      context.targets->transitionTo(cmd, k_ssaoRawTarget, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
      const D3D12_CPU_DESCRIPTOR_HANDLE source = context.targets->find(k_ssaoRawTarget)->srv;
      cmd->SetGraphicsRootDescriptorTable(1, context.descriptors->stage(&source, 1));
      drawInto(context, k_ssaoBlurTarget);
   }

   void drawInto(OPassContext& context, const wchar_t* dstKey)
   {
      context.targets->transitionTo(context.cmd, dstKey, D3D12_RESOURCE_STATE_RENDER_TARGET);
      const D3D12_CPU_DESCRIPTOR_HANDLE rtv = context.targets->find(dstKey)->rtv;

      context.cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
      context.ctx->setFullViewport();
      context.cmd->DrawInstanced(3, 1, 0, 0);
   }

   void execute(OPassContext& context)
   {
      if (!m_ready)
         return;

      recordOcclusion(context);
      recordBlur(context);
   }
};


// -----------------------------------------------------------------------------
// OSsaoPass Implementation
// -----------------------------------------------------------------------------
OSsaoPass::OSsaoPass() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OSsaoPass::~OSsaoPass() noexcept = default;
// -----------------------------------------------------------------------------
const wchar_t* OSsaoPass::name(void) const
{
   return L"Ssao";
}
// -----------------------------------------------------------------------------
bool OSsaoPass::build(OPassContext& context)
{
   return m_pImpl->build(context);
}
// -----------------------------------------------------------------------------
void OSsaoPass::onResize(OPassContext&, std::uint32_t, std::uint32_t)
{
   // Reads the shared depth + normal targets, writes the shared SSAO targets; the noise
   // + kernel are size-independent, so nothing to rebuild here.
}
// -----------------------------------------------------------------------------
void OSsaoPass::execute(OPassContext& context)
{
   m_pImpl->execute(context);
}
// -----------------------------------------------------------------------------
void OSsaoPass::releaseDevice(void)
{
   m_pImpl->releaseDevice();
}
// -----------------------------------------------------------------------------
bool OSsaoPass::isEnabled(void) const
{
   return m_pImpl->m_enabled;
}
// -----------------------------------------------------------------------------
void OSsaoPass::setEnabled(bool enabled)
{
   m_pImpl->m_enabled = enabled;
}
// -----------------------------------------------------------------------------
