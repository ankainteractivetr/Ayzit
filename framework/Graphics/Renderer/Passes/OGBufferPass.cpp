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
#include "OGBufferPass.hpp"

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
#include "framework/Graphics/Animation/OAnimationSampler.hpp"

// Shader bytecode the build (FxCompile) emitted from the .hlsl sources.
#include "GBufferVS.h"
#include "GBufferPS.h"
#include "ShadowVS.h"

#include <DirectXMath.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <vector>

using namespace anka::Graphics::Renderer;
using namespace anka::Graphics::D3D12;
using namespace anka::Graphics::Animation;
using namespace DirectX;

using anka::Graphics::Model::Material;
using anka::Graphics::Model::Mesh;
using anka::Graphics::Model::ModelBone;
using anka::Graphics::Model::TextureSlot;
using anka::Graphics::Model::Vertex;
using ModelData = anka::Graphics::Model::Model;


namespace
{
   constexpr std::uint32_t k_slotSize {256};
   constexpr std::uint32_t k_textureCount {static_cast<std::uint32_t>(TextureSlot::Count)};   // 6: base/normal/metal-rough/emissive/occlusion/height

   constexpr std::uint32_t k_maxBones {static_cast<std::uint32_t>(ModelBone::k_maxBones)};
   constexpr std::uint32_t k_bonePaletteBytes {k_maxBones * static_cast<std::uint32_t>(sizeof(XMFLOAT4X4))};

   // The default 1x1 BGRA stand-ins (source-heap slots 0..2): white for base/metal-rough/
   // occlusion (ignored by the scalar path), a flat tangent-space normal, and black emissive.
   const std::uint8_t k_whitePixel[4]      {255, 255, 255, 255};
   const std::uint8_t k_flatNormalPixel[4] {255, 128, 128, 255};   // BGRA of (0.5, 0.5, 1.0)
   const std::uint8_t k_blackPixel[4]      {0, 0, 0, 255};

   constexpr std::uint32_t k_whiteSlot {0};
   constexpr std::uint32_t k_normalSlot {1};
   constexpr std::uint32_t k_blackSlot {2};
   constexpr std::uint32_t k_modelTextureBase {3};

   // Mirrors the HLSL Frame cbuffer.
   struct FrameConstants
   {
      XMFLOAT4X4 viewProj;
      XMFLOAT4   cameraPos;
   };

   // Mirrors the HLSL Object cbuffer. params = (metallic, roughness, skinned, hasOcclusion);
   // texFlags = (hasBaseColor, hasNormal, hasMetallicRough, hasEmissive).
   struct ObjectConstants
   {
      XMFLOAT4X4 world;
      XMFLOAT4X4 worldInvTrans;
      XMFLOAT4   baseColor;
      XMFLOAT4   emissive;
      XMFLOAT4   params;
      XMFLOAT4   texFlags;
      XMFLOAT4   control;   // x heightScale, y hasHeight, z POM layers, w _
   };

   constexpr float k_heightScale {0.05f};   // displacement + parallax depth scale
   constexpr float k_pomLayers {32.0f};

   // The directional shadow map: a square depth target rendered from the light. Typeless
   // so it is both a depth target (D32) and a shader resource (R32_FLOAT) for the PCF read.
   constexpr std::uint32_t k_shadowSize {2048};
   constexpr DXGI_FORMAT   k_shadowResFormat {DXGI_FORMAT_R32_TYPELESS};
   constexpr DXGI_FORMAT   k_shadowDepthFormat {DXGI_FORMAT_D32_FLOAT};
   constexpr DXGI_FORMAT   k_shadowSrvFormat {DXGI_FORMAT_R32_FLOAT};

   // The default source-heap slot for a texture a material omits.
   std::uint32_t defaultSlot(TextureSlot slot)
   {
      if (slot == TextureSlot::Normal)
         return k_normalSlot;
      if (slot == TextureSlot::Emissive || slot == TextureSlot::Height)
         return k_blackSlot;   // black height = flat (no displacement / parallax)

      return k_whiteSlot;
   }
}


// -----------------------------------------------------------------------------
// OGBufferPass::Impl Definition
// -----------------------------------------------------------------------------
struct OGBufferPass::Impl
{
   struct GpuMesh
   {
      winrt::com_ptr<ID3D12Resource> vertexBuffer;
      winrt::com_ptr<ID3D12Resource> indexBuffer;
      D3D12_VERTEX_BUFFER_VIEW       vbv {};
      D3D12_INDEX_BUFFER_VIEW        ibv {};
      std::uint32_t                  indexCount {0};
   };

   // One draw: a mesh placed by its node (rigid) or the bone palette (skinned), its
   // material-texture source-heap slots (TextureSlot::Count of them), and the static
   // material constants.
   struct GpuDraw
   {
      std::uint32_t meshIndex {0};
      int           nodeIndex {-1};
      bool          skinned {false};

      std::array<std::uint32_t, k_textureCount> textureSlots {k_whiteSlot, k_normalSlot, k_whiteSlot, k_blackSlot, k_whiteSlot, k_blackSlot};
      XMFLOAT4 baseColor {1.0f, 1.0f, 1.0f, 1.0f};
      XMFLOAT4 emissive  {0.0f, 0.0f, 0.0f, 1.0f};
      XMFLOAT4 params    {0.0f, 1.0f, 0.0f, 0.0f};
      XMFLOAT4 texFlags  {0.0f, 0.0f, 0.0f, 0.0f};
      XMFLOAT4 control   {0.0f, 0.0f, 0.0f, 0.0f};
   };

   bool m_enabled {true};
   bool m_pipelineReady {false};
   bool m_hasModel {false};

   // Whether the shadow maps hold valid depth this frame. False at startup and after a
   // model unloads, so the idle path clears them to lit before the grid PCF samples them
   // (a fresh committed depth resource is undefined; a stale map shows the old model's
   // shadow on the empty floor). Set true once the maps are cleared or rendered.
   bool m_shadowsInitialized {false};

   ID3D12Device* m_device {nullptr};

   winrt::com_ptr<ID3D12RootSignature> m_rootSignature;

   // One G-buffer pipeline per fill mode, selected per frame from the view: solid +
   // wireframe (a rasterizer fill state) and point (a point-topology PSO -- D3D12 has no
   // point fill mode, so a vertex becomes a one-pixel fragment). The shadow pass keeps
   // its own solid pipeline, so the cast shadow stays a proper silhouette in every mode.
   winrt::com_ptr<ID3D12PipelineState> m_pipelineSolid;
   winrt::com_ptr<ID3D12PipelineState> m_pipelineWireframe;
   winrt::com_ptr<ID3D12PipelineState> m_pipelinePoint;

   winrt::com_ptr<ID3D12Resource> m_frameCb;
   std::byte*                     m_frameCbMapped {nullptr};

   winrt::com_ptr<ID3D12Resource> m_boneCb;
   std::byte*                     m_boneCbMapped {nullptr};

   // The non-shader-visible source heap: defaults (0..2) then one SRV per model texture.
   winrt::com_ptr<ID3D12DescriptorHeap>        m_srvHeap;
   std::uint32_t                               m_srvSize {0};
   winrt::com_ptr<ID3D12Resource>              m_whiteTexture;
   winrt::com_ptr<ID3D12Resource>              m_flatNormalTexture;
   winrt::com_ptr<ID3D12Resource>              m_blackTexture;
   std::vector<winrt::com_ptr<ID3D12Resource>> m_textures;

   std::vector<GpuMesh>           m_meshes;
   std::vector<bool>              m_meshSkinned;
   std::vector<GpuDraw>           m_draws;
   winrt::com_ptr<ID3D12Resource> m_objectCb;
   std::byte*                     m_objectCbMapped {nullptr};

   Skeleton          m_skeleton;
   OAnimationSampler m_sampler;
   SkeletonPose      m_pose;
   int               m_activeClip {-1};
   double            m_animTime {0.0};

   // One directional light's shadow map: the model's depth rendered from that light, plus
   // its DSV/SRV and a per-frame CB carrying that light's view-projection. The root
   // signature + pipeline that draw into it are shared across the two maps.
   struct ShadowMap
   {
      winrt::com_ptr<ID3D12Resource>       map;
      winrt::com_ptr<ID3D12DescriptorHeap> dsvHeap;   // 1 DSV
      winrt::com_ptr<ID3D12DescriptorHeap> srvHeap;   // 1 SRV (non-shader-visible source)
      D3D12_RESOURCE_STATES                state {D3D12_RESOURCE_STATE_DEPTH_WRITE};
      winrt::com_ptr<ID3D12Resource>       frameCb;
      std::byte*                           frameCbMapped {nullptr};
   };

   // Two shadow casters -- the fixed sun + the camera-following key -- each fit to the
   // model's world bounds every frame; the lighting + grid passes PCF-sample both.
   anka::Graphics::Model::BoundingBox  m_bounds;
   ShadowMap                           m_sunShadow;
   ShadowMap                           m_cameraShadow;
   winrt::com_ptr<ID3D12RootSignature> m_shadowRootSignature;
   winrt::com_ptr<ID3D12PipelineState> m_shadowPipeline;

   //
   // Build: pipeline state + constant buffers
   //

   bool build(OPassContext& context)
   {
      if (m_pipelineReady)
         return true;

      m_device = context.ctx->device();
      createRootSignature();
      createPipeline(*context.ctx);
      createFrameConstantBuffer();
      createBoneConstantBuffer();
      createShadow();

      m_pipelineReady = true;
      return true;
   }

   //
   // Shadow map: depth from the directional light (reused by the lighting pass for PCF)
   //

   void createShadow(void)
   {
      createShadowPipeline();
      createShadowResources(m_sunShadow);
      createShadowResources(m_cameraShadow);
   }

   void createShadowResources(ShadowMap& sm)
   {
      createShadowMap(sm);
      createShadowViews(sm);
      createShadowFrameConstantBuffer(sm);
   }

   void createShadowMap(ShadowMap& sm)
   {
      const D3D12_HEAP_PROPERTIES heap = heapProperties(D3D12_HEAP_TYPE_DEFAULT);
      D3D12_RESOURCE_DESC desc = texture2DDescription(k_shadowResFormat, k_shadowSize, k_shadowSize);
      desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

      D3D12_CLEAR_VALUE clear {};
      clear.Format             = k_shadowDepthFormat;
      clear.DepthStencil.Depth = 1.0f;
      winrt::check_hresult(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
         D3D12_RESOURCE_STATE_DEPTH_WRITE, &clear, IID_PPV_ARGS(sm.map.put())));
      sm.state = D3D12_RESOURCE_STATE_DEPTH_WRITE;
   }

   winrt::com_ptr<ID3D12DescriptorHeap> makeShadowHeap(D3D12_DESCRIPTOR_HEAP_TYPE type) const
   {
      D3D12_DESCRIPTOR_HEAP_DESC desc {};
      desc.Type           = type;
      desc.NumDescriptors = 1;

      winrt::com_ptr<ID3D12DescriptorHeap> heap;
      winrt::check_hresult(m_device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(heap.put())));
      return heap;
   }

   void createShadowViews(ShadowMap& sm)
   {
      sm.dsvHeap = makeShadowHeap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
      sm.srvHeap = makeShadowHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

      createShadowDsv(sm);
      createShadowSrv(sm);
   }

   void createShadowDsv(ShadowMap& sm)
   {
      D3D12_DEPTH_STENCIL_VIEW_DESC dsv {};
      dsv.Format        = k_shadowDepthFormat;
      dsv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
      m_device->CreateDepthStencilView(sm.map.get(), &dsv, sm.dsvHeap->GetCPUDescriptorHandleForHeapStart());
   }

   void createShadowSrv(ShadowMap& sm)
   {
      D3D12_SHADER_RESOURCE_VIEW_DESC srv {};
      srv.Format                  = k_shadowSrvFormat;
      srv.ViewDimension           = D3D12_SRV_DIMENSION_TEXTURE2D;
      srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
      srv.Texture2D.MipLevels     = 1;
      m_device->CreateShaderResourceView(sm.map.get(), &srv, sm.srvHeap->GetCPUDescriptorHandleForHeapStart());
   }

   // b0 light view-projection (the Frame slot), b1 object (world), b2 bones -- the bindings
   // ShadowVS declares via the shared surface; no color target, depth + slope bias only.
   void createShadowPipeline(void)
   {
      ORootSigBuilder rs;
      rs.addCbv(0, D3D12_SHADER_VISIBILITY_VERTEX)
        .addCbv(1, D3D12_SHADER_VISIBILITY_VERTEX)
        .addCbv(2, D3D12_SHADER_VISIBILITY_VERTEX);
      m_shadowRootSignature = rs.build(m_device);

      D3D12_INPUT_ELEMENT_DESC layout[8];
      fillInputLayout(layout);

      OPsoBuilder pso;
      pso.rootSignature(m_shadowRootSignature.get())
         .vertexShader(g_ShadowVS, sizeof(g_ShadowVS))
         .inputLayout(layout, 8)
         .noRenderTargets()
         .depthStencil(k_shadowDepthFormat)
         .cullMode(D3D12_CULL_MODE_NONE)
         .depthBias(100, 2.5f, 0.0f);
      m_shadowPipeline = pso.build(m_device);
   }

   void createShadowFrameConstantBuffer(ShadowMap& sm)
   {
      const std::uint64_t bytes = static_cast<std::uint64_t>(k_slotSize) * OD3D12Context::k_frameCount;

      sm.frameCb = createUploadBuffer(bytes);
      mapPersistent(sm.frameCb.get(), &sm.frameCbMapped);
   }

   D3D12_STATIC_SAMPLER_DESC linearSampler(void) const
   {
      D3D12_STATIC_SAMPLER_DESC sampler {};
      sampler.Filter           = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
      sampler.AddressU         = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
      sampler.AddressV         = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
      sampler.AddressW         = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
      sampler.MaxLOD           = D3D12_FLOAT32_MAX;
      sampler.ShaderRegister   = 0;
      sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;   // VS samples the height map too

      return sampler;
   }

   // b0 frame, b1 object (all stages), b2 bones (vertex), t0..t5 material textures (all
   // stages -- the VS samples the height map for displacement), s0 linear-wrap.
   void createRootSignature(void)
   {
      ORootSigBuilder builder;
      builder.addCbv(0, D3D12_SHADER_VISIBILITY_ALL)
             .addCbv(1, D3D12_SHADER_VISIBILITY_ALL)
             .addCbv(2, D3D12_SHADER_VISIBILITY_VERTEX)
             .addSrvTable(0, k_textureCount, D3D12_SHADER_VISIBILITY_ALL)
             .addStaticSampler(linearSampler());

      m_rootSignature = builder.build(m_device);
   }

   D3D12_INPUT_ELEMENT_DESC element(const char* semantic, DXGI_FORMAT format, UINT offset) const
   {
      D3D12_INPUT_ELEMENT_DESC desc {};
      desc.SemanticName      = semantic;
      desc.Format            = format;
      desc.AlignedByteOffset = offset;
      desc.InputSlotClass    = D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;

      return desc;
   }

   void fillInputLayout(D3D12_INPUT_ELEMENT_DESC* layout) const
   {
      layout[0] = element("POSITION",     DXGI_FORMAT_R32G32B32_FLOAT,    0);
      layout[1] = element("NORMAL",       DXGI_FORMAT_R32G32B32_FLOAT,    12);
      layout[2] = element("TANGENT",      DXGI_FORMAT_R32G32B32_FLOAT,    24);
      layout[3] = element("BITANGENT",    DXGI_FORMAT_R32G32B32_FLOAT,    36);
      layout[4] = element("TEXCOORD",     DXGI_FORMAT_R32G32_FLOAT,       48);
      layout[5] = element("COLOR",        DXGI_FORMAT_R32G32B32A32_FLOAT, 56);
      layout[6] = element("BLENDINDICES", DXGI_FORMAT_R32G32B32A32_UINT,  72);
      layout[7] = element("BLENDWEIGHT",  DXGI_FORMAT_R32G32B32A32_FLOAT, 88);
   }

   // CULL_NONE: a viewer must never hide a face (the G-buffer keeps this invariant; the
   // pixel shader flips the normal toward the eye). Three render targets + shared depth.
   void createPipeline(OD3D12Context& context)
   {
      D3D12_INPUT_ELEMENT_DESC layout[8];
      fillInputLayout(layout);

      const DXGI_FORMAT formats[3] {k_gAlbedoAoFormat, k_gNormalRoughFormat, k_gEmissiveMetalFormat};

      OPsoBuilder builder;
      builder.rootSignature(m_rootSignature.get())
             .vertexShader(g_GBufferVS, sizeof(g_GBufferVS))
             .pixelShader(g_GBufferPS, sizeof(g_GBufferPS))
             .inputLayout(layout, 8)
             .renderTargets(formats, 3)
             .depthStencil(context.depthFormat())
             .cullMode(D3D12_CULL_MODE_NONE);

      buildFillVariants(builder);
   }

   // The three fill PSOs off one shared base: solid, wireframe (rasterizer fill), and
   // point (point-topology class; the fill state is moot for points). Built last->first
   // unaffected since each setter only overrides what it names.
   void buildFillVariants(OPsoBuilder& builder)
   {
      m_pipelineSolid     = builder.fillMode(D3D12_FILL_MODE_SOLID).build(m_device);
      m_pipelineWireframe = builder.fillMode(D3D12_FILL_MODE_WIREFRAME).build(m_device);
      m_pipelinePoint     = builder.fillMode(D3D12_FILL_MODE_SOLID)
                                   .primitiveTopologyType(D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT).build(m_device);
   }

   winrt::com_ptr<ID3D12Resource> createUploadBuffer(std::uint64_t bytes) const
   {
      const D3D12_HEAP_PROPERTIES heap = heapProperties(D3D12_HEAP_TYPE_UPLOAD);
      const D3D12_RESOURCE_DESC   desc = bufferDescription(bytes);

      winrt::com_ptr<ID3D12Resource> resource;
      winrt::check_hresult(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
         D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(resource.put())));
      return resource;
   }

   void mapPersistent(ID3D12Resource* resource, std::byte** mapped) const
   {
      const D3D12_RANGE noRead {0, 0};
      winrt::check_hresult(resource->Map(0, &noRead, reinterpret_cast<void**>(mapped)));
   }

   void createFrameConstantBuffer(void)
   {
      const std::uint64_t bytes = static_cast<std::uint64_t>(k_slotSize) * OD3D12Context::k_frameCount;

      m_frameCb = createUploadBuffer(bytes);
      mapPersistent(m_frameCb.get(), &m_frameCbMapped);
   }

   void createBoneConstantBuffer(void)
   {
      const std::uint64_t bytes = static_cast<std::uint64_t>(k_bonePaletteBytes) * OD3D12Context::k_frameCount;

      m_boneCb = createUploadBuffer(bytes);
      mapPersistent(m_boneCb.get(), &m_boneCbMapped);
   }

   //
   // Model upload
   //

   bool setModel(OD3D12Context& context, const ModelData& model)
   {
      if (!m_pipelineReady)
         return false;

      clearModel(context);
      if (model.empty())
         return true;

      try {
         uploadModel(context, model);
      } catch (const winrt::hresult_error&) {
         releaseModel();
         return false;
      }
      m_hasModel = true;
      return true;
   }

   void uploadModel(OD3D12Context& context, const ModelData& model)
   {
      context.beginUpload();
      uploadMeshes(context, model);
      uploadTextures(context, model);
      context.endUpload();

      createSrvHeap(model);
      buildDrawList(model);
      createObjectConstantBuffer();
      m_skeleton = buildSkeleton(model);
      m_bounds   = model.bounds;
   }

   bool isSkinnedMesh(const Mesh& mesh) const
   {
      for (const Vertex& vertex : mesh.vertices)
         if (vertex.boneWeights.x + vertex.boneWeights.y + vertex.boneWeights.z + vertex.boneWeights.w > 0.0f)
            return true;

      return false;
   }

   void uploadMeshes(OD3D12Context& context, const ModelData& model)
   {
      m_meshes.reserve(model.meshes.size());
      m_meshSkinned.reserve(model.meshes.size());

      for (const auto& mesh : model.meshes) {
         m_meshes.push_back(uploadMesh(context, mesh));
         m_meshSkinned.push_back(isSkinnedMesh(mesh));
      }
   }

   void fillMeshViews(GpuMesh& gpu, const Mesh& mesh) const
   {
      if (!gpu.vertexBuffer || !gpu.indexBuffer)
         return;

      gpu.vbv = {gpu.vertexBuffer->GetGPUVirtualAddress(), static_cast<UINT>(mesh.vertices.size() * sizeof(Vertex)), sizeof(Vertex)};
      gpu.ibv = {gpu.indexBuffer->GetGPUVirtualAddress(), static_cast<UINT>(mesh.indices.size() * sizeof(std::uint32_t)), DXGI_FORMAT_R32_UINT};
      gpu.indexCount = static_cast<std::uint32_t>(mesh.indices.size());
   }

   GpuMesh uploadMesh(OD3D12Context& context, const Mesh& mesh)
   {
      GpuMesh gpu;
      const std::uint64_t vbBytes = mesh.vertices.size() * sizeof(Vertex);
      const std::uint64_t ibBytes = mesh.indices.size() * sizeof(std::uint32_t);

      gpu.vertexBuffer = context.createBuffer(mesh.vertices.data(), vbBytes, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);
      gpu.indexBuffer  = context.createBuffer(mesh.indices.data(), ibBytes, D3D12_RESOURCE_STATE_INDEX_BUFFER);
      fillMeshViews(gpu, mesh);
      return gpu;
   }

   winrt::com_ptr<ID3D12Resource> uploadTexture(OD3D12Context& context, const anka::Graphics::Model::ModelTexture& texture) const
   {
      const anka::Graphics::Image::DecodedImage& image = texture.image;
      if (image.empty())
         return nullptr;

      return context.createTexture(image.pixels(), image.width(), image.height(), image.stride());
   }

   void uploadTextures(OD3D12Context& context, const ModelData& model)
   {
      m_whiteTexture      = context.createTexture(k_whitePixel, 1, 1, 4);
      m_flatNormalTexture = context.createTexture(k_flatNormalPixel, 1, 1, 4);
      m_blackTexture      = context.createTexture(k_blackPixel, 1, 1, 4);
      m_textures.reserve(model.textures.size());

      for (const auto& texture : model.textures)
         m_textures.push_back(uploadTexture(context, texture));
   }

   //
   // Texture descriptors (a non-shader-visible source heap; the frame ring copies from it)
   //

   winrt::com_ptr<ID3D12DescriptorHeap> makeSrvHeap(std::uint32_t count) const
   {
      D3D12_DESCRIPTOR_HEAP_DESC desc {};
      desc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
      desc.NumDescriptors = count;
      desc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

      winrt::com_ptr<ID3D12DescriptorHeap> heap;
      winrt::check_hresult(m_device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(heap.put())));
      return heap;
   }

   D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc(void) const
   {
      D3D12_SHADER_RESOURCE_VIEW_DESC desc {};
      desc.Format                  = DXGI_FORMAT_B8G8R8A8_UNORM;
      desc.ViewDimension           = D3D12_SRV_DIMENSION_TEXTURE2D;
      desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
      desc.Texture2D.MipLevels     = 1;

      return desc;
   }

   D3D12_CPU_DESCRIPTOR_HANDLE srvHandle(std::uint32_t slot) const
   {
      D3D12_CPU_DESCRIPTOR_HANDLE handle = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
      handle.ptr += static_cast<SIZE_T>(slot) * m_srvSize;

      return handle;
   }

   void createSrv(ID3D12Resource* texture, std::uint32_t slot)
   {
      const D3D12_SHADER_RESOURCE_VIEW_DESC desc = srvDesc();
      m_device->CreateShaderResourceView(texture, &desc, srvHandle(slot));
   }

   // A model texture's SRV, or white for a slot whose decode failed (so the slot is
   // always a valid descriptor; the material's flag still routes it to the scalar path).
   void createModelTextureSrv(std::uint32_t index)
   {
      ID3D12Resource* texture = m_textures[index] ? m_textures[index].get() : m_whiteTexture.get();
      createSrv(texture, k_modelTextureBase + index);
   }

   void createSrvHeap(const ModelData& model)
   {
      m_srvHeap = makeSrvHeap(k_modelTextureBase + static_cast<std::uint32_t>(model.textures.size()));
      m_srvSize = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

      createSrv(m_whiteTexture.get(), k_whiteSlot);
      createSrv(m_flatNormalTexture.get(), k_normalSlot);
      createSrv(m_blackTexture.get(), k_blackSlot);
      for (std::uint32_t i = 0; i < model.textures.size(); ++i)
         createModelTextureSrv(i);
   }

   //
   // Draw list (resolve per-mesh material + texture source slots once)
   //

   bool validTexture(int texture) const
   {
      if (texture < 0 || static_cast<std::size_t>(texture) >= m_textures.size())
         return false;

      return m_textures[texture] != nullptr;
   }

   Material materialFor(const ModelData& model, std::uint32_t meshIndex) const
   {
      const int materialIndex = model.meshes[meshIndex].materialIndex;
      if (materialIndex < 0 || static_cast<std::size_t>(materialIndex) >= model.materials.size())
         return Material {};

      return model.materials[materialIndex];
   }

   // The source-heap slot a material's texture resolves to: the model texture, or the
   // default stand-in when the slot is empty or its decode failed.
   std::uint32_t slotFor(const Material& material, TextureSlot slot) const
   {
      const int texture = material.texture(slot);
      if (!validTexture(texture))
         return defaultSlot(slot);

      return k_modelTextureBase + static_cast<std::uint32_t>(texture);
   }

   float has(const Material& material, TextureSlot slot) const
   {
      return validTexture(material.texture(slot)) ? 1.0f : 0.0f;
   }

   void fillDrawTextures(const Material& material, GpuDraw& draw) const
   {
      draw.textureSlots[0] = slotFor(material, TextureSlot::BaseColor);
      draw.textureSlots[1] = slotFor(material, TextureSlot::Normal);
      draw.textureSlots[2] = slotFor(material, TextureSlot::MetallicRoughness);
      draw.textureSlots[3] = slotFor(material, TextureSlot::Emissive);
      draw.textureSlots[4] = slotFor(material, TextureSlot::Occlusion);
      draw.textureSlots[5] = slotFor(material, TextureSlot::Height);
   }

   void fillDrawMaterial(const Material& material, GpuDraw& draw) const
   {
      const auto& base = material.baseColor;
      const auto& glow = material.emissive;

      const float hasHeight = has(material, TextureSlot::Height);

      draw.baseColor = {base.x, base.y, base.z, base.w};
      draw.emissive  = {glow.x, glow.y, glow.z, 1.0f};
      draw.params    = {material.metallic, material.roughness, draw.skinned ? 1.0f : 0.0f, has(material, TextureSlot::Occlusion)};
      draw.texFlags  = {has(material, TextureSlot::BaseColor), has(material, TextureSlot::Normal),
                        has(material, TextureSlot::MetallicRoughness), has(material, TextureSlot::Emissive)};
      draw.control   = {k_heightScale, hasHeight, k_pomLayers, 0.0f};
   }

   GpuDraw makeDraw(const ModelData& model, std::uint32_t meshIndex, int nodeIndex) const
   {
      GpuDraw draw;
      draw.meshIndex = meshIndex;
      draw.nodeIndex = nodeIndex;
      draw.skinned   = meshIndex < m_meshSkinned.size() && m_meshSkinned[meshIndex];

      const Material material = materialFor(model, meshIndex);
      fillDrawTextures(material, draw);
      fillDrawMaterial(material, draw);
      return draw;
   }

   void addNodeMeshes(const ModelData& model, std::uint32_t nodeIndex)
   {
      for (std::uint32_t mesh : model.nodes[nodeIndex].meshes)
         m_draws.push_back(makeDraw(model, mesh, static_cast<int>(nodeIndex)));
   }

   void addAllMeshes(const ModelData& model)
   {
      for (std::uint32_t i = 0; i < model.meshes.size(); ++i)
         m_draws.push_back(makeDraw(model, i, -1));
   }

   void buildDrawList(const ModelData& model)
   {
      m_draws.clear();

      if (model.nodes.empty()) {
         addAllMeshes(model);
         return;
      }

      for (std::uint32_t i = 0; i < model.nodes.size(); ++i)
         addNodeMeshes(model, i);
   }

   // One texture table (k_textureCount slots) per draw -- the worst-case slots this pass
   // stages into the shared descriptor ring in a frame. The renderer grows the ring to
   // fit this plus the fullscreen passes so reserve() never wraps and clobbers a table an
   // earlier draw in the same command list still references (silent texture corruption).
   std::uint32_t descriptorBudget(void) const
   {
      return static_cast<std::uint32_t>(m_draws.size()) * k_textureCount;
   }

   //
   // Per-object constant buffer (one region per frame in flight)
   //

   std::uint64_t objectStride(void) const
   {
      return static_cast<std::uint64_t>(m_draws.size()) * k_slotSize;
   }

   void createObjectConstantBuffer(void)
   {
      if (m_draws.empty())
         return;

      const std::uint64_t bytes = objectStride() * OD3D12Context::k_frameCount;
      m_objectCb = createUploadBuffer(bytes);
      mapPersistent(m_objectCb.get(), &m_objectCbMapped);
   }

   void releaseObjectBuffer(void)
   {
      if (m_objectCb && m_objectCbMapped)
         m_objectCb->Unmap(0, nullptr);

      m_objectCbMapped = nullptr;
      m_objectCb = nullptr;
   }

   //
   // Teardown
   //

   void clearModelCpuState(void)
   {
      m_meshSkinned.clear();
      m_draws.clear();
      m_pose.nodeGlobals.clear();
      m_pose.bonePalette.clear();
      m_skeleton = Skeleton {};
   }

   void releaseModelGpuState(void)
   {
      m_meshes.clear();
      m_textures.clear();
      releaseObjectBuffer();

      m_srvHeap = nullptr;
      m_whiteTexture = nullptr;
      m_flatNormalTexture = nullptr;
      m_blackTexture = nullptr;
      m_srvSize = 0;
   }

   void releaseModel(void)
   {
      clearModelCpuState();
      releaseModelGpuState();
      m_hasModel = false;
      m_shadowsInitialized = false;   // re-clear the maps to lit on the next idle frame
   }

   void clearModel(OD3D12Context& context)
   {
      context.waitForGpu();
      releaseModel();
   }

   void unmapShadowFrame(ShadowMap& sm)
   {
      if (sm.frameCb && sm.frameCbMapped)
         sm.frameCb->Unmap(0, nullptr);
      sm.frameCbMapped = nullptr;
   }

   void unmapConstantBuffers(void)
   {
      if (m_frameCb && m_frameCbMapped)
         m_frameCb->Unmap(0, nullptr);
      if (m_boneCb && m_boneCbMapped)
         m_boneCb->Unmap(0, nullptr);
      unmapShadowFrame(m_sunShadow);
      unmapShadowFrame(m_cameraShadow);

      m_frameCbMapped = nullptr;
      m_boneCbMapped = nullptr;
   }

   void releaseShadowMap(ShadowMap& sm)
   {
      sm.frameCb = nullptr;
      sm.srvHeap = nullptr;
      sm.dsvHeap = nullptr;
      sm.map = nullptr;
   }

   void releaseShadow(void)
   {
      m_shadowPipeline = nullptr;
      m_shadowRootSignature = nullptr;
      releaseShadowMap(m_sunShadow);
      releaseShadowMap(m_cameraShadow);
   }

   void releasePipeline(void)
   {
      unmapConstantBuffers();
      releaseShadow();

      m_frameCb = nullptr;
      m_boneCb = nullptr;
      m_pipelineSolid = nullptr;
      m_pipelineWireframe = nullptr;
      m_pipelinePoint = nullptr;
      m_rootSignature = nullptr;
      m_device = nullptr;
      m_pipelineReady = false;
   }

   void releaseDevice(void)
   {
      releaseModel();
      releasePipeline();
   }

   void updateAnimation(int clipIndex, double timeSeconds)
   {
      m_activeClip = clipIndex;
      m_animTime   = timeSeconds;
   }

   //
   // Per-frame constants
   //

   FrameConstants makeFrameConstants(const RenderView& view) const
   {
      FrameConstants constants {};
      XMStoreFloat4x4(&constants.viewProj, XMMatrixTranspose(XMLoadFloat4x4(&view.viewProj)));
      constants.cameraPos = view.cameraPos;

      return constants;
   }

   void bindFrameConstants(ID3D12GraphicsCommandList* cmd, const RenderView& view, std::uint32_t frame)
   {
      const FrameConstants constants = makeFrameConstants(view);
      std::memcpy(m_frameCbMapped + static_cast<std::size_t>(frame) * k_slotSize, &constants, sizeof(FrameConstants));

      cmd->SetGraphicsRootConstantBufferView(0, m_frameCb->GetGPUVirtualAddress() + static_cast<std::uint64_t>(frame) * k_slotSize);
   }

   XMMATRIX drawWorld(const GpuDraw& draw) const
   {
      if (draw.skinned || draw.nodeIndex < 0 || static_cast<std::size_t>(draw.nodeIndex) >= m_pose.nodeGlobals.size())
         return XMMatrixIdentity();

      return XMLoadFloat4x4(&m_pose.nodeGlobals[draw.nodeIndex]);
   }

   ObjectConstants makeObjectConstants(const GpuDraw& draw) const
   {
      ObjectConstants constants {};
      const XMMATRIX world = drawWorld(draw);
      XMStoreFloat4x4(&constants.world, XMMatrixTranspose(world));
      XMStoreFloat4x4(&constants.worldInvTrans, XMMatrixInverse(nullptr, world));

      constants.baseColor = draw.baseColor;
      constants.emissive  = draw.emissive;
      constants.params    = {draw.params.x, draw.params.y, draw.skinned ? 1.0f : 0.0f, draw.params.w};
      constants.texFlags  = draw.texFlags;
      constants.control   = draw.control;
      return constants;
   }

   void fillObjectConstants(std::uint32_t frame)
   {
      std::byte* base = m_objectCbMapped + static_cast<std::size_t>(frame) * objectStride();

      for (std::size_t i = 0; i < m_draws.size(); ++i) {
         const ObjectConstants constants = makeObjectConstants(m_draws[i]);
         std::memcpy(base + i * k_slotSize, &constants, sizeof(ObjectConstants));
      }
   }

   void writeBoneMatrices(std::byte* slot, std::size_t count) const
   {
      for (std::size_t i = 0; i < count; ++i) {
         XMFLOAT4X4 transposed;
         XMStoreFloat4x4(&transposed, XMMatrixTranspose(XMLoadFloat4x4(&m_pose.bonePalette[i])));
         std::memcpy(slot + i * sizeof(XMFLOAT4X4), &transposed, sizeof(XMFLOAT4X4));
      }
   }

   void padIdentityBones(std::byte* slot, std::size_t count) const
   {
      XMFLOAT4X4 identity;
      XMStoreFloat4x4(&identity, XMMatrixIdentity());

      for (std::size_t i = count; i < k_maxBones; ++i)
         std::memcpy(slot + i * sizeof(XMFLOAT4X4), &identity, sizeof(XMFLOAT4X4));
   }

   void fillBoneConstants(std::uint32_t frame)
   {
      std::byte* slot = m_boneCbMapped + static_cast<std::size_t>(frame) * k_bonePaletteBytes;
      const std::size_t count = (std::min<std::size_t>)(m_pose.bonePalette.size(), k_maxBones);

      writeBoneMatrices(slot, count);
      padIdentityBones(slot, count);
   }

   void bindBoneConstants(ID3D12GraphicsCommandList* cmd, std::uint32_t frame)
   {
      cmd->SetGraphicsRootConstantBufferView(2, m_boneCb->GetGPUVirtualAddress() + static_cast<std::uint64_t>(frame) * k_bonePaletteBytes);
   }

   //
   // G-buffer target binding + clear
   //

   void transitionWrite(OPassContext& context)
   {
      context.targets->transitionTo(context.cmd, k_gAlbedoAoTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
      context.targets->transitionTo(context.cmd, k_gNormalRoughTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
      context.targets->transitionTo(context.cmd, k_gEmissiveMetalTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
      context.ctx->transitionDepth(context.cmd, D3D12_RESOURCE_STATE_DEPTH_WRITE);
   }

   void clearTarget(ID3D12GraphicsCommandList* cmd, const D3D12_CPU_DESCRIPTOR_HANDLE& rtv) const
   {
      const float zero[4] {0.0f, 0.0f, 0.0f, 0.0f};
      cmd->ClearRenderTargetView(rtv, zero, 0, nullptr);
   }

   void bindTargets(OPassContext& context)
   {
      transitionWrite(context);

      const D3D12_CPU_DESCRIPTOR_HANDLE rtvs[3] {
         context.targets->find(k_gAlbedoAoTarget)->rtv,
         context.targets->find(k_gNormalRoughTarget)->rtv,
         context.targets->find(k_gEmissiveMetalTarget)->rtv};
      const D3D12_CPU_DESCRIPTOR_HANDLE dsv = context.ctx->depthDsv();

      context.cmd->OMSetRenderTargets(3, rtvs, FALSE, &dsv);
      for (const auto& rtv : rtvs)
         clearTarget(context.cmd, rtv);

      context.cmd->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
      context.ctx->setFullViewport();
   }

   //
   // Frame recording
   //

   // The pipeline for the requested fill mode (0 solid, 1 wireframe, 2 point); solid is
   // the fallback for any out-of-range value a hand-edited setting might carry.
   ID3D12PipelineState* pipelineFor(std::uint32_t fillMode) const
   {
      if (fillMode == 1u)
         return m_pipelineWireframe.get();
      if (fillMode == 2u)
         return m_pipelinePoint.get();

      return m_pipelineSolid.get();
   }

   void bindPipeline(ID3D12GraphicsCommandList* cmd, std::uint32_t fillMode)
   {
      cmd->SetGraphicsRootSignature(m_rootSignature.get());
      cmd->SetPipelineState(pipelineFor(fillMode));
      cmd->IASetPrimitiveTopology(fillMode == 2u ? D3D_PRIMITIVE_TOPOLOGY_POINTLIST
                                                 : D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
   }

   void bindObjectConstants(ID3D12GraphicsCommandList* cmd, std::uint32_t frame, std::uint32_t slot)
   {
      const std::uint64_t offset = static_cast<std::uint64_t>(frame) * objectStride() + static_cast<std::uint64_t>(slot) * k_slotSize;
      cmd->SetGraphicsRootConstantBufferView(1, m_objectCb->GetGPUVirtualAddress() + offset);
   }

   // Assemble the draw's material textures (TextureSlot::Count of them) into a contiguous
   // table in the frame descriptor ring and bind it (root param 3 = t0..t5).
   void bindTextures(OPassContext& context, const GpuDraw& draw)
   {
      D3D12_CPU_DESCRIPTOR_HANDLE sources[k_textureCount];
      for (std::uint32_t i = 0; i < k_textureCount; ++i)
         sources[i] = srvHandle(draw.textureSlots[i]);

      const D3D12_GPU_DESCRIPTOR_HANDLE table = context.descriptors->stage(sources, k_textureCount);
      context.cmd->SetGraphicsRootDescriptorTable(3, table);
   }

   void bindGeometry(ID3D12GraphicsCommandList* cmd, const GpuMesh& mesh)
   {
      cmd->IASetVertexBuffers(0, 1, &mesh.vbv);
      cmd->IASetIndexBuffer(&mesh.ibv);
   }

   void recordDraw(OPassContext& context, const GpuDraw& draw, std::uint32_t frame, std::uint32_t slot)
   {
      const GpuMesh& mesh = m_meshes[draw.meshIndex];
      if (!mesh.vertexBuffer || !mesh.indexBuffer || mesh.indexCount == 0)
         return;

      bindObjectConstants(context.cmd, frame, slot);
      bindTextures(context, draw);
      bindGeometry(context.cmd, mesh);
      context.cmd->DrawIndexedInstanced(mesh.indexCount, 1, 0, 0, 0);
   }

   void recordScene(OPassContext& context)
   {
      bindPipeline(context.cmd, context.view->fillMode);
      bindFrameConstants(context.cmd, *context.view, context.frameIndex);
      bindBoneConstants(context.cmd, context.frameIndex);

      for (std::size_t i = 0; i < m_draws.size(); ++i)
         recordDraw(context, m_draws[i], context.frameIndex, static_cast<std::uint32_t>(i));
   }

   // Pose the skeleton + push this frame's object + bone constants; both the shadow and
   // the G-buffer render read them, so the pose is computed once per frame.
   void poseAndFill(std::uint32_t frame)
   {
      m_sampler.pose(m_skeleton, m_activeClip, m_animTime, m_pose);
      fillObjectConstants(frame);
      fillBoneConstants(frame);
   }

   //
   // Shadow render (depth from the light into the shadow map)
   //

   DirectX::XMVECTOR shadowUp(DirectX::XMVECTOR lightDir) const
   {
      return std::abs(XMVectorGetY(lightDir)) > 0.99f ? XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f)
                                                      : XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
   }

   // An orthographic light frustum that just contains the model's world bounds, looking
   // from the given directional light's direction toward the center (RTR4 §7.4) -- the
   // fixed sun's shadow. Recomputed each frame so it tracks the bounds.
   XMMATRIX computeDirectionalViewProj(const XMFLOAT4& lightDir) const
   {
      const XMFLOAT3 centerF = m_bounds.center();
      const XMVECTOR center  = XMLoadFloat3(&centerF);
      const float    radius  = (std::max)(m_bounds.diagonal() * 0.5f, 0.5f);
      const XMVECTOR dir     = XMVector3Normalize(XMVectorSet(lightDir.x, lightDir.y, lightDir.z, 0.0f));
      const XMVECTOR eye     = XMVectorAdd(center, XMVectorScale(dir, radius * 2.0f));

      const XMMATRIX viewMtx = XMMatrixLookAtLH(eye, center, shadowUp(dir));
      const XMMATRIX projMtx = XMMatrixOrthographicLH(radius * 2.0f, radius * 2.0f, radius * 0.1f, radius * 4.0f);
      return XMMatrixMultiply(viewMtx, projMtx);
   }

   // A PERSPECTIVE light frustum from the camera spot's position along its axis (the spot
   // is a positioned light, unlike the sun), FOV = its full cone, near/far bracketing the
   // model -- the spot's real-time shadow, recomputed every frame as the camera moves.
   XMMATRIX computeSpotViewProj(const RenderView& view, float fovY) const
   {
      const XMVECTOR eye = XMLoadFloat4(&view.spotPos);   // the offset key position, NOT the camera eye
      const XMVECTOR fwd = XMVector3Normalize(XMLoadFloat4(&view.cameraSpotDir));
      const XMMATRIX viewMtx = XMMatrixLookAtLH(eye, XMVectorAdd(eye, fwd), shadowUp(fwd));

      return XMMatrixMultiply(viewMtx, spotProjection(fovY, view.cameraSpotRefDist));
   }

   XMMATRIX spotProjection(float fovY, float refDist) const
   {
      const float radius = (std::max)(m_bounds.diagonal() * 0.5f, 0.5f);
      const float nearZ  = (std::max)(0.05f * radius, refDist - radius * 2.0f);
      const float farZ   = refDist + radius * 2.0f;

      return XMMatrixPerspectiveFovLH(fovY, 1.0f, nearZ, farZ);
   }

   void fillShadowFrame(ShadowMap& sm, std::uint32_t frame, const XMMATRIX& lightViewProj)
   {
      FrameConstants constants {};
      XMStoreFloat4x4(&constants.viewProj, XMMatrixTranspose(lightViewProj));
      constants.cameraPos = {0.0f, 0.0f, 0.0f, 1.0f};

      std::memcpy(sm.frameCbMapped + static_cast<std::size_t>(frame) * k_slotSize, &constants, sizeof(FrameConstants));
   }

   void transitionShadow(ID3D12GraphicsCommandList* cmd, ShadowMap& sm, D3D12_RESOURCE_STATES state)
   {
      if (sm.state == state)
         return;

      const D3D12_RESOURCE_BARRIER barrier = transition(sm.map.get(), sm.state, state);
      cmd->ResourceBarrier(1, &barrier);
      sm.state = state;
   }

   void setShadowViewport(ID3D12GraphicsCommandList* cmd) const
   {
      const D3D12_VIEWPORT viewport {0.0f, 0.0f, static_cast<float>(k_shadowSize), static_cast<float>(k_shadowSize), 0.0f, 1.0f};
      const D3D12_RECT     scissor {0, 0, static_cast<LONG>(k_shadowSize), static_cast<LONG>(k_shadowSize)};

      cmd->RSSetViewports(1, &viewport);
      cmd->RSSetScissorRects(1, &scissor);
   }

   void beginShadowRender(ShadowMap& sm, ID3D12GraphicsCommandList* cmd, std::uint32_t frame)
   {
      transitionShadow(cmd, sm, D3D12_RESOURCE_STATE_DEPTH_WRITE);
      const D3D12_CPU_DESCRIPTOR_HANDLE dsv = sm.dsvHeap->GetCPUDescriptorHandleForHeapStart();
      cmd->OMSetRenderTargets(0, nullptr, FALSE, &dsv);
      cmd->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);

      setShadowViewport(cmd);
      cmd->SetGraphicsRootSignature(m_shadowRootSignature.get());
      cmd->SetPipelineState(m_shadowPipeline.get());
      cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
      cmd->SetGraphicsRootConstantBufferView(0, sm.frameCb->GetGPUVirtualAddress() + static_cast<std::uint64_t>(frame) * k_slotSize);
   }

   void recordShadowDraw(ID3D12GraphicsCommandList* cmd, const GpuDraw& draw, std::uint32_t frame, std::uint32_t slot)
   {
      const GpuMesh& mesh = m_meshes[draw.meshIndex];
      if (!mesh.vertexBuffer || !mesh.indexBuffer || mesh.indexCount == 0)
         return;

      bindObjectConstants(cmd, frame, slot);   // b1 world (the same posed object CB)
      bindGeometry(cmd, mesh);
      cmd->DrawIndexedInstanced(mesh.indexCount, 1, 0, 0, 0);
   }

   // Render the model's depth from one light into its shadow map (the caller supplies the
   // light view-projection -- orthographic for the sun, perspective for the spot).
   void renderShadowMap(OPassContext& context, ShadowMap& sm, const XMMATRIX& lightViewProj)
   {
      fillShadowFrame(sm, context.frameIndex, lightViewProj);

      ID3D12GraphicsCommandList* cmd = context.cmd;
      beginShadowRender(sm, cmd, context.frameIndex);
      bindBoneConstants(cmd, context.frameIndex);   // b2 bone palette (shared with the G-buffer)

      for (std::size_t i = 0; i < m_draws.size(); ++i)
         recordShadowDraw(cmd, m_draws[i], context.frameIndex, static_cast<std::uint32_t>(i));

      transitionShadow(cmd, sm, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
   }

   // Pose the model once, then render both casters from that pose -- the fixed sun
   // (orthographic) and the camera spot (perspective, FOV = its full cone) -- publishing
   // each light view-projection to the shared context for the lighting + grid PCF.
   void renderShadows(OPassContext& context)
   {
      poseAndFill(context.frameIndex);

      const XMMATRIX sunVp  = computeDirectionalViewProj(context.view->sunDir);
      const XMMATRIX spotVp = computeSpotViewProj(*context.view, context.lights->spotOuterAngle * 2.0f);
      XMStoreFloat4x4(&context.sunShadowViewProj, sunVp);
      XMStoreFloat4x4(&context.cameraShadowViewProj, spotVp);

      renderShadowMap(context, m_sunShadow, sunVp);
      renderShadowMap(context, m_cameraShadow, spotVp);
      m_shadowsInitialized = true;   // maps now hold this model's real depth
   }

   // Clear one shadow map to fully-lit depth (1.0) and park it readable. A committed
   // DEFAULT-heap depth resource is undefined until written, so without this the grid's
   // floor-shadow PCF would sample garbage depth on the empty viewport before any model
   // is loaded (speckle on drivers that don't zero VRAM). The clear value at creation is
   // only a fast-clear hint, not an actual clear.
   void clearShadowToLit(ID3D12GraphicsCommandList* cmd, ShadowMap& sm)
   {
      transitionShadow(cmd, sm, D3D12_RESOURCE_STATE_DEPTH_WRITE);
      const D3D12_CPU_DESCRIPTOR_HANDLE dsv = sm.dsvHeap->GetCPUDescriptorHandleForHeapStart();
      cmd->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
      transitionShadow(cmd, sm, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
   }

   // No model loaded: park both shadow maps as readable so the consumers' SRVs stay valid.
   // Clear them to lit depth the first idle frame so the grid's PCF reads 1.0 (no shadow),
   // not uninitialized depth, on the empty viewport.
   void idleShadows(ID3D12GraphicsCommandList* cmd)
   {
      if (!m_shadowsInitialized) {
         clearShadowToLit(cmd, m_sunShadow);
         clearShadowToLit(cmd, m_cameraShadow);
         m_shadowsInitialized = true;
         return;
      }

      transitionShadow(cmd, m_sunShadow, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
      transitionShadow(cmd, m_cameraShadow, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
   }

   // Publish both shadow maps to the lighting + grid passes, render the model's depth-
   // from-light into each (when a model is loaded), then bind + clear the G-buffer and
   // record the draws.
   void execute(OPassContext& context)
   {
      context.sunShadowSrv    = m_sunShadow.srvHeap->GetCPUDescriptorHandleForHeapStart();
      context.cameraShadowSrv = m_cameraShadow.srvHeap->GetCPUDescriptorHandleForHeapStart();

      if (m_pipelineReady && m_hasModel)
         renderShadows(context);
      else
         idleShadows(context.cmd);

      bindTargets(context);
      if (m_pipelineReady && m_hasModel)
         recordScene(context);
   }
};


// -----------------------------------------------------------------------------
// OGBufferPass Implementation
// -----------------------------------------------------------------------------
OGBufferPass::OGBufferPass() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OGBufferPass::~OGBufferPass() noexcept = default;
// -----------------------------------------------------------------------------
const wchar_t* OGBufferPass::name(void) const
{
   return L"GBuffer";
}
// -----------------------------------------------------------------------------
bool OGBufferPass::build(OPassContext& context)
{
   return m_pImpl->build(context);
}
// -----------------------------------------------------------------------------
void OGBufferPass::onResize(OPassContext&, std::uint32_t, std::uint32_t)
{
   // The G-buffer targets live in the shared pool, which the renderer rebuilds on resize;
   // this pass owns no size-dependent resources.
}
// -----------------------------------------------------------------------------
void OGBufferPass::execute(OPassContext& context)
{
   m_pImpl->execute(context);
}
// -----------------------------------------------------------------------------
void OGBufferPass::releaseDevice(void)
{
   m_pImpl->releaseDevice();
}
// -----------------------------------------------------------------------------
bool OGBufferPass::isEnabled(void) const
{
   return m_pImpl->m_enabled;
}
// -----------------------------------------------------------------------------
void OGBufferPass::setEnabled(bool enabled)
{
   m_pImpl->m_enabled = enabled;
}
// -----------------------------------------------------------------------------
bool OGBufferPass::setModel(OD3D12Context& context, const ModelData& model)
{
   return m_pImpl->setModel(context, model);
}
// -----------------------------------------------------------------------------
void OGBufferPass::clearModel(OD3D12Context& context)
{
   m_pImpl->clearModel(context);
}
// -----------------------------------------------------------------------------
void OGBufferPass::updateAnimation(int clipIndex, double timeSeconds)
{
   m_pImpl->updateAnimation(clipIndex, timeSeconds);
}
// -----------------------------------------------------------------------------
std::uint32_t OGBufferPass::descriptorBudget(void) const
{
   return m_pImpl->descriptorBudget();
}
// -----------------------------------------------------------------------------
