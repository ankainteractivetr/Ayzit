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
#include "OIblBaker.hpp"

#include "framework/Graphics/D3D12/OD3D12Context.hpp"
#include "framework/Graphics/D3D12/D3D12Common.hpp"
#include "framework/Graphics/D3D12/ORootSigBuilder.hpp"
#include "framework/Graphics/D3D12/OPsoBuilder.hpp"
#include "framework/Graphics/Image/OImageFileReader.hpp"
#include "framework/Graphics/Image/DecodedImage.hpp"
#include "framework/System/Process/ExecutablePath.hpp"

#include "FullscreenVS.h"
#include "IblSkyPS.h"
#include "IblIrradiancePS.h"

#include <array>
#include <cstdint>
#include <filesystem>

using namespace anka::Graphics::Renderer;
using namespace anka::Graphics::D3D12;

using anka::Graphics::Image::DecodedImage;
using anka::Graphics::Image::OImageFileReader;
namespace fs = std::filesystem;


namespace
{
   constexpr std::uint32_t k_faces {6};
   constexpr std::uint32_t k_envSize {256};
   constexpr std::uint32_t k_irradianceSize {32};   // diffuse irradiance is low-frequency
   constexpr DXGI_FORMAT   k_envFormat {DXGI_FORMAT_R16G16B16A16_FLOAT};       // procedural HDR sky
   constexpr DXGI_FORMAT   k_skyboxFormat {DXGI_FORMAT_B8G8R8A8_UNORM_SRGB};   // loaded sky faces (sRGB)

   // The six face files (in the Skybox folder beside the exe) and the D3D cube faces
   // they map onto: right=+X, left=-X, top=+Y, bottom=-Y, front=+Z, back=-Z.
   const wchar_t* const k_faceFiles[k_faces] {L"right.jpg", L"left.jpg", L"top.jpg", L"bottom.jpg", L"front.jpg", L"back.jpg"};
}


// -----------------------------------------------------------------------------
// OIblBaker::Impl Definition
// -----------------------------------------------------------------------------
struct OIblBaker::Impl
{
   bool m_built {false};

   ID3D12Device* m_device {nullptr};

   // The environment cube + the irradiance cube convolved from it. The two non-shader-
   // visible SRVs the lighting pass samples live together in m_srvHeap: env at slot 0,
   // irradiance at slot 1.
   winrt::com_ptr<ID3D12Resource>       m_envCube;
   winrt::com_ptr<ID3D12Resource>       m_irradianceCube;
   winrt::com_ptr<ID3D12DescriptorHeap> m_rtvHeap;          // env face RTVs (procedural path)
   winrt::com_ptr<ID3D12DescriptorHeap> m_irradianceRtvHeap;// irradiance face RTVs
   winrt::com_ptr<ID3D12DescriptorHeap> m_srvHeap;          // source SRVs: env (0), irradiance (1)
   std::uint32_t                        m_rtvSize {0};
   std::uint32_t                        m_srvSize {0};
   DXGI_FORMAT                          m_envSrvFormat {k_envFormat};

   winrt::com_ptr<ID3D12RootSignature> m_rootSignature;     // sky bake
   winrt::com_ptr<ID3D12PipelineState> m_pipeline;          // sky bake

   // Convolution: a shader-visible heap holding the env SRV the irradiance shader samples,
   // plus its root signature + pipeline.
   winrt::com_ptr<ID3D12DescriptorHeap> m_envBakeHeap;
   winrt::com_ptr<ID3D12RootSignature>  m_convolveRootSig;
   winrt::com_ptr<ID3D12PipelineState>  m_irradiancePso;

   bool build(OD3D12Context& context, const float sunDir[3])
   {
      if (m_built)
         return true;

      m_device = context.device();
      createSourceHeap();
      if (!loadSkyboxCube(context))
         bakeProceduralCube(context, sunDir);

      bakeIrradiance(context);
      m_built = true;
      return true;
   }

   // The two source SRVs the lighting pass samples (env at slot 0, irradiance at slot 1)
   // share one non-shader-visible heap; the frame descriptor ring copies them out.
   void createSourceHeap(void)
   {
      m_srvHeap = makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 2);
      m_srvSize = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
   }

   D3D12_CPU_DESCRIPTOR_HANDLE sourceHandle(std::uint32_t slot) const
   {
      D3D12_CPU_DESCRIPTOR_HANDLE handle = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
      handle.ptr += static_cast<SIZE_T>(slot) * m_srvSize;

      return handle;
   }

   void writeCubeSrv(std::uint32_t slot, DXGI_FORMAT format, ID3D12Resource* cube)
   {
      D3D12_SHADER_RESOURCE_VIEW_DESC srv {};
      srv.Format                  = format;
      srv.ViewDimension           = D3D12_SRV_DIMENSION_TEXTURECUBE;
      srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
      srv.TextureCube.MipLevels   = 1;

      m_device->CreateShaderResourceView(cube, &srv, sourceHandle(slot));
   }

   // The shipped six-face skybox (in the Skybox folder beside the exe) takes precedence;
   // if it is absent the procedural sky is baked instead, so the viewer always has an
   // environment.
   bool loadSkyboxCube(OD3D12Context& context)
   {
      std::array<DecodedImage, k_faces> faces;
      if (!readSkyboxFaces(faces))
         return false;

      createUploadCube(faces[0].width());
      uploadFaces(context, faces);
      return true;
   }

   bool readSkyboxFaces(std::array<DecodedImage, k_faces>& faces) const
   {
      const fs::path dir = anka::System::Process::executableDirectory() / L"Skybox";

      for (std::uint32_t i = 0; i < k_faces; ++i) {
         faces[i] = OImageFileReader::getInstance().read((dir / k_faceFiles[i]).wstring());
         if (faces[i].empty())
            return false;
      }
      return true;
   }

   void uploadFaces(OD3D12Context& context, const std::array<DecodedImage, k_faces>& faces)
   {
      context.beginUpload();
      for (std::uint32_t i = 0; i < k_faces; ++i)
         context.uploadIntoSubresource(m_envCube.get(), i, faces[i].pixels(), faces[i].height(), faces[i].stride());

      context.barrierUpload(m_envCube.get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
      context.endUpload();
   }

   void bakeProceduralCube(OD3D12Context& context, const float sunDir[3])
   {
      createRenderResources();
      createPipeline();
      bake(context, sunDir);
   }

   //
   // Resources: the cubemap, its six face RTVs, and the cube SRV
   //

   D3D12_RESOURCE_DESC cubeDesc(DXGI_FORMAT format, std::uint32_t size, D3D12_RESOURCE_FLAGS flags) const
   {
      D3D12_RESOURCE_DESC desc {};
      desc.Dimension        = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
      desc.Width            = size;
      desc.Height           = size;
      desc.DepthOrArraySize = static_cast<UINT16>(k_faces);
      desc.MipLevels        = 1;
      desc.Format           = format;
      desc.SampleDesc.Count = 1;
      desc.Flags            = flags;

      return desc;
   }

   // A clear value is only legal (and only needed) for a render-target cube; an upload
   // cube (loaded faces) is filled by copy and takes none.
   winrt::com_ptr<ID3D12Resource> makeCube(DXGI_FORMAT format, std::uint32_t size, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state)
   {
      const D3D12_HEAP_PROPERTIES heap = heapProperties(D3D12_HEAP_TYPE_DEFAULT);
      const D3D12_RESOURCE_DESC   desc = cubeDesc(format, size, flags);

      D3D12_CLEAR_VALUE clear {};
      clear.Format   = format;
      clear.Color[3] = 1.0f;
      const bool renderable = (flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET) != 0;

      winrt::com_ptr<ID3D12Resource> cube;
      winrt::check_hresult(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
         state, renderable ? &clear : nullptr, IID_PPV_ARGS(cube.put())));
      return cube;
   }

   winrt::com_ptr<ID3D12DescriptorHeap> makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE type, std::uint32_t count) const
   {
      D3D12_DESCRIPTOR_HEAP_DESC desc {};
      desc.Type           = type;
      desc.NumDescriptors = count;

      winrt::com_ptr<ID3D12DescriptorHeap> heap;
      winrt::check_hresult(m_device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(heap.put())));
      return heap;
   }

   D3D12_CPU_DESCRIPTOR_HANDLE faceRtv(std::uint32_t face) const
   {
      D3D12_CPU_DESCRIPTOR_HANDLE handle = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
      handle.ptr += static_cast<SIZE_T>(face) * m_rtvSize;

      return handle;
   }

   void createFaceRtv(std::uint32_t face)
   {
      D3D12_RENDER_TARGET_VIEW_DESC rtv {};
      rtv.Format                         = k_envFormat;
      rtv.ViewDimension                  = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
      rtv.Texture2DArray.FirstArraySlice = face;
      rtv.Texture2DArray.ArraySize       = 1;

      m_device->CreateRenderTargetView(m_envCube.get(), &rtv, faceRtv(face));
   }

   // The procedural path: a renderable HDR cube + its six face RTVs (the sky is rendered
   // into them) + the env SRV at source slot 0.
   void createRenderResources(void)
   {
      m_envCube = makeCube(k_envFormat, k_envSize, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET);
      m_rtvHeap = makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, k_faces);
      m_rtvSize = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

      for (std::uint32_t face = 0; face < k_faces; ++face)
         createFaceRtv(face);
      m_envSrvFormat = k_envFormat;
      writeCubeSrv(0, k_envFormat, m_envCube.get());
   }

   // The skybox path: an sRGB cube the loaded faces are copied into (no RTVs needed).
   void createUploadCube(std::uint32_t size)
   {
      m_envCube = makeCube(k_skyboxFormat, size, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST);
      m_envSrvFormat = k_skyboxFormat;
      writeCubeSrv(0, k_skyboxFormat, m_envCube.get());
   }

   // Sky bake pipeline: a fullscreen triangle + the procedural-sky PS, the face index +
   // sun direction passed as root constants (b0).
   void createPipeline(void)
   {
      ORootSigBuilder rs;
      rs.addRootConstants(0, 4, D3D12_SHADER_VISIBILITY_PIXEL);
      m_rootSignature = rs.build(m_device);

      OPsoBuilder pso;
      pso.rootSignature(m_rootSignature.get())
         .vertexShader(g_FullscreenVS, sizeof(g_FullscreenVS))
         .pixelShader(g_IblSkyPS, sizeof(g_IblSkyPS))
         .renderTarget(k_envFormat)
         .disableDepth()
         .cullMode(D3D12_CULL_MODE_NONE);
      m_pipeline = pso.build(m_device);
   }

   //
   // Bake: render the sky into each face, via a one-shot command list
   //

   void setFaceViewport(ID3D12GraphicsCommandList* cmd) const
   {
      const D3D12_VIEWPORT viewport {0.0f, 0.0f, static_cast<float>(k_envSize), static_cast<float>(k_envSize), 0.0f, 1.0f};
      const D3D12_RECT     scissor {0, 0, static_cast<LONG>(k_envSize), static_cast<LONG>(k_envSize)};

      cmd->RSSetViewports(1, &viewport);
      cmd->RSSetScissorRects(1, &scissor);
   }

   void recordFace(ID3D12GraphicsCommandList* cmd, std::uint32_t face, const float sunDir[3])
   {
      const D3D12_CPU_DESCRIPTOR_HANDLE rtv = faceRtv(face);
      cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);

      const float params[4] {static_cast<float>(face), sunDir[0], sunDir[1], sunDir[2]};
      cmd->SetGraphicsRoot32BitConstants(0, 4, params, 0);
      cmd->DrawInstanced(3, 1, 0, 0);
   }

   void recordBake(ID3D12GraphicsCommandList* cmd, const float sunDir[3])
   {
      cmd->SetGraphicsRootSignature(m_rootSignature.get());
      cmd->SetPipelineState(m_pipeline.get());
      cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
      setFaceViewport(cmd);

      for (std::uint32_t face = 0; face < k_faces; ++face)
         recordFace(cmd, face, sunDir);

      const D3D12_RESOURCE_BARRIER toRead = transition(m_envCube.get(),
         D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
      cmd->ResourceBarrier(1, &toRead);
   }

   // Record + submit + drain a one-shot command list (the worker is not running at build
   // time, so the queue is ours). The recorder fills the open list with the bake's draws.
   template <typename Record>
   void runOnce(OD3D12Context& context, Record&& record)
   {
      winrt::com_ptr<ID3D12CommandAllocator> allocator;
      winrt::check_hresult(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(allocator.put())));

      winrt::com_ptr<ID3D12GraphicsCommandList> cmd;
      winrt::check_hresult(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.get(), nullptr, IID_PPV_ARGS(cmd.put())));

      record(cmd.get());
      winrt::check_hresult(cmd->Close());

      ID3D12CommandList* lists[] = {cmd.get()};
      context.queue()->ExecuteCommandLists(1, lists);
      context.waitForGpu();
   }

   void bake(OD3D12Context& context, const float sunDir[3])
   {
      runOnce(context, [this, sunDir](ID3D12GraphicsCommandList* cmd) { recordBake(cmd, sunDir); });
   }

   //
   // Irradiance convolution (env cube -> diffuse irradiance cube)
   //

   D3D12_STATIC_SAMPLER_DESC linearClampSampler(void) const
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

   // b0 root constants (face index), t0 environment cube, s0 linear-clamp.
   void createConvolvePipeline(void)
   {
      ORootSigBuilder rs;
      rs.addRootConstants(0, 4, D3D12_SHADER_VISIBILITY_PIXEL)
        .addSrvTable(0, 1, D3D12_SHADER_VISIBILITY_PIXEL)
        .addStaticSampler(linearClampSampler());
      m_convolveRootSig = rs.build(m_device);

      OPsoBuilder pso;
      pso.rootSignature(m_convolveRootSig.get())
         .vertexShader(g_FullscreenVS, sizeof(g_FullscreenVS))
         .pixelShader(g_IblIrradiancePS, sizeof(g_IblIrradiancePS))
         .renderTarget(k_envFormat)
         .disableDepth()
         .cullMode(D3D12_CULL_MODE_NONE);
      m_irradiancePso = pso.build(m_device);
   }

   // A shader-visible heap holding the env SRV the convolution samples.
   void createEnvBakeHeap(void)
   {
      D3D12_DESCRIPTOR_HEAP_DESC desc {};
      desc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
      desc.NumDescriptors = 1;
      desc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
      winrt::check_hresult(m_device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(m_envBakeHeap.put())));

      D3D12_SHADER_RESOURCE_VIEW_DESC srv {};
      srv.Format                  = m_envSrvFormat;
      srv.ViewDimension           = D3D12_SRV_DIMENSION_TEXTURECUBE;
      srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
      srv.TextureCube.MipLevels   = 1;
      m_device->CreateShaderResourceView(m_envCube.get(), &srv, m_envBakeHeap->GetCPUDescriptorHandleForHeapStart());
   }

   D3D12_CPU_DESCRIPTOR_HANDLE irradianceFaceRtv(std::uint32_t face) const
   {
      D3D12_CPU_DESCRIPTOR_HANDLE handle = m_irradianceRtvHeap->GetCPUDescriptorHandleForHeapStart();
      handle.ptr += static_cast<SIZE_T>(face) * m_rtvSize;

      return handle;
   }

   void createIrradianceFaceRtv(std::uint32_t face)
   {
      D3D12_RENDER_TARGET_VIEW_DESC rtv {};
      rtv.Format                         = k_envFormat;
      rtv.ViewDimension                  = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
      rtv.Texture2DArray.FirstArraySlice = face;
      rtv.Texture2DArray.ArraySize       = 1;

      m_device->CreateRenderTargetView(m_irradianceCube.get(), &rtv, irradianceFaceRtv(face));
   }

   void createIrradianceResources(void)
   {
      m_irradianceCube    = makeCube(k_envFormat, k_irradianceSize, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET);
      m_irradianceRtvHeap = makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, k_faces);
      m_rtvSize           = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

      for (std::uint32_t face = 0; face < k_faces; ++face)
         createIrradianceFaceRtv(face);
      writeCubeSrv(1, k_envFormat, m_irradianceCube.get());
   }

   void setIrradianceViewport(ID3D12GraphicsCommandList* cmd) const
   {
      const D3D12_VIEWPORT viewport {0.0f, 0.0f, static_cast<float>(k_irradianceSize), static_cast<float>(k_irradianceSize), 0.0f, 1.0f};
      const D3D12_RECT     scissor {0, 0, static_cast<LONG>(k_irradianceSize), static_cast<LONG>(k_irradianceSize)};

      cmd->RSSetViewports(1, &viewport);
      cmd->RSSetScissorRects(1, &scissor);
   }

   void recordIrradianceFace(ID3D12GraphicsCommandList* cmd, std::uint32_t face)
   {
      const D3D12_CPU_DESCRIPTOR_HANDLE rtv = irradianceFaceRtv(face);
      cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);

      const float params[4] {static_cast<float>(face), 0.0f, 0.0f, 0.0f};
      cmd->SetGraphicsRoot32BitConstants(0, 4, params, 0);
      cmd->SetGraphicsRootDescriptorTable(1, m_envBakeHeap->GetGPUDescriptorHandleForHeapStart());
      cmd->DrawInstanced(3, 1, 0, 0);
   }

   void recordIrradianceBake(ID3D12GraphicsCommandList* cmd)
   {
      ID3D12DescriptorHeap* heaps[] = {m_envBakeHeap.get()};
      cmd->SetDescriptorHeaps(1, heaps);
      cmd->SetGraphicsRootSignature(m_convolveRootSig.get());
      cmd->SetPipelineState(m_irradiancePso.get());
      cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
      setIrradianceViewport(cmd);

      for (std::uint32_t face = 0; face < k_faces; ++face)
         recordIrradianceFace(cmd, face);

      const D3D12_RESOURCE_BARRIER toRead = transition(m_irradianceCube.get(),
         D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
      cmd->ResourceBarrier(1, &toRead);
   }

   // Build the irradiance resources + convolution pipeline, then convolve the env cube
   // into the irradiance cube in one submit (the env cube is already a shader resource).
   void bakeIrradiance(OD3D12Context& context)
   {
      createIrradianceResources();
      createConvolvePipeline();
      createEnvBakeHeap();

      runOnce(context, [this](ID3D12GraphicsCommandList* cmd) { recordIrradianceBake(cmd); });
   }

   void release(void)
   {
      m_irradiancePso = nullptr;
      m_convolveRootSig = nullptr;
      m_envBakeHeap = nullptr;
      m_irradianceRtvHeap = nullptr;
      m_irradianceCube = nullptr;
      m_pipeline = nullptr;
      m_rootSignature = nullptr;
      m_srvHeap = nullptr;
      m_rtvHeap = nullptr;
      m_envCube = nullptr;
      m_device = nullptr;
      m_built = false;
   }
};


// -----------------------------------------------------------------------------
// OIblBaker Implementation
// -----------------------------------------------------------------------------
OIblBaker::OIblBaker() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OIblBaker::~OIblBaker() noexcept = default;
// -----------------------------------------------------------------------------
bool OIblBaker::build(OD3D12Context& context, const float sunDir[3])
{
   return m_pImpl->build(context, sunDir);
}
// -----------------------------------------------------------------------------
void OIblBaker::release(void)
{
   m_pImpl->release();
}
// -----------------------------------------------------------------------------
D3D12_CPU_DESCRIPTOR_HANDLE OIblBaker::environmentSrv(void) const
{
   return m_pImpl->sourceHandle(0);
}
// -----------------------------------------------------------------------------
D3D12_CPU_DESCRIPTOR_HANDLE OIblBaker::irradianceSrv(void) const
{
   return m_pImpl->sourceHandle(1);
}
// -----------------------------------------------------------------------------
