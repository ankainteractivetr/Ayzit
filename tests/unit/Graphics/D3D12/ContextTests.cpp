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

#include "framework/Graphics/D3D12/D3D12Common.hpp"
#include "framework/Graphics/D3D12/OFrameDescriptorRing.hpp"
#include "framework/Graphics/D3D12/OPsoBuilder.hpp"
#include "framework/Graphics/D3D12/ORenderTarget.hpp"
#include "framework/Graphics/D3D12/ORenderTargetPool.hpp"
#include "framework/Graphics/D3D12/ORootSigBuilder.hpp"
#include "support/GpuSession.hpp"
#include "support/ObjectContract.hpp"

#include "FullscreenVS.h"

using namespace anka::Graphics::D3D12;
using namespace ayzit::Tests;

// ---------------------------------------------------------------------------------------
// Description helpers
// ---------------------------------------------------------------------------------------

TEST(D3D12CommonTest, AlignsUpToAPowerOfTwo)
{
   EXPECT_EQ(0u, alignUp(0, 256));
   EXPECT_EQ(256u, alignUp(1, 256));
   EXPECT_EQ(256u, alignUp(256, 256));
   EXPECT_EQ(512u, alignUp(257, 256));
   EXPECT_EQ(7u, alignUp(7, 1));
   EXPECT_EQ(1ull << 40, alignUp((1ull << 40) - 5, 65'536));
}

TEST(D3D12CommonTest, DescribesResources)
{
   const D3D12_RESOURCE_DESC buffer {bufferDescription(5'000'000'000)};
   EXPECT_EQ(D3D12_RESOURCE_DIMENSION_BUFFER, buffer.Dimension);
   EXPECT_EQ(5'000'000'000u, buffer.Width);
   EXPECT_EQ(D3D12_TEXTURE_LAYOUT_ROW_MAJOR, buffer.Layout);

   const D3D12_RESOURCE_DESC texture {texture2DDescription(DXGI_FORMAT_R8_UNORM, 7, 9)};
   EXPECT_EQ(7u, texture.Width);
   EXPECT_EQ(9u, texture.Height);
   EXPECT_EQ(1u, texture.MipLevels);
   EXPECT_EQ(DXGI_FORMAT_R8_UNORM, texture.Format);
   EXPECT_EQ(D3D12_HEAP_TYPE_UPLOAD, heapProperties(D3D12_HEAP_TYPE_UPLOAD).Type);
}

TEST(D3D12CommonTest, ATransitionCoversTheWholeResource)
{
   const D3D12_RESOURCE_BARRIER barrier {transition(nullptr, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PRESENT)};

   EXPECT_EQ(D3D12_RESOURCE_BARRIER_TYPE_TRANSITION, barrier.Type);
   EXPECT_EQ(D3D12_RESOURCE_STATE_COPY_DEST, barrier.Transition.StateBefore);
   EXPECT_EQ(D3D12_RESOURCE_STATE_PRESENT, barrier.Transition.StateAfter);
   EXPECT_EQ(D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, barrier.Transition.Subresource);
}

// ---------------------------------------------------------------------------------------
// Context
// ---------------------------------------------------------------------------------------

namespace
{
   // A live device (the graphics card, or the software adapter where there is none).
   class D3D12ContextTest : public testing::Test
   {
      protected:
         void SetUp() override { ASSERT_TRUE(m_context.initialize(64, 32)); }

         void TearDown() override
         {
            EXPECT_EQ("", validationErrors(m_context.device()));
            m_context.deinitialize();
         }

         // Runs 'work' inside an open frame and waits until the GPU has executed it, so
         // everything the test owns may be destroyed afterwards.
         template <typename Work>
         void record(Work work)
         {
            m_context.beginFrameForSlot(0);
            work(m_context.commandList());
            m_context.closeExecuteAndSignalProduce();
            m_context.waitForGpu();
         }

         UINT64 descriptorSize(void) const
         {
            return m_context.device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
         }

         OD3D12Context& m_context {OD3D12Context::getInstance()};
   };
}

TEST_F(D3D12ContextTest, HonoursTheObjectContract)
{
   expectObjectContract(m_context);
}

TEST_F(D3D12ContextTest, InitializingCreatesEverything)
{
   EXPECT_TRUE(m_context.isInitialized());
   EXPECT_NE(nullptr, m_context.device());
   EXPECT_NE(nullptr, m_context.queue());
   EXPECT_NE(nullptr, m_context.fence());
   EXPECT_NE(nullptr, m_context.commandList());
   EXPECT_EQ(64u, m_context.width());
   EXPECT_EQ(64u, m_context.depth()->GetDesc().Width);
   EXPECT_EQ(DXGI_FORMAT_R8G8B8A8_UNORM, m_context.backBufferFormat());
   EXPECT_EQ(DXGI_FORMAT_D32_FLOAT, m_context.depthFormat());
   EXPECT_EQ(DXGI_FORMAT_R32_FLOAT, m_context.depthSrvFormat());
}

TEST_F(D3D12ContextTest, InitializingTwiceKeepsTheDevice)
{
   ID3D12Device* device {m_context.device()};
   EXPECT_TRUE(m_context.initialize(999, 999));
   EXPECT_EQ(device, m_context.device());
   EXPECT_EQ(64u, m_context.width());
}

TEST_F(D3D12ContextTest, CanBeRestarted)
{
   EXPECT_TRUE(m_context.deinitialize());
   EXPECT_TRUE(m_context.deinitialize());
   EXPECT_FALSE(m_context.isInitialized());
   EXPECT_EQ(nullptr, m_context.device());
   EXPECT_FALSE(m_context.beginUpload());
   EXPECT_FALSE(m_context.resize(8, 8));
   EXPECT_NO_THROW(m_context.waitForGpu());
   EXPECT_FALSE(m_context.initialize(0, 8));
   EXPECT_FALSE(m_context.initialize(8, 0));
   EXPECT_TRUE(m_context.initialize(8, 8));
}

TEST_F(D3D12ContextTest, ResizingRebuildsTheDepthBuffer)
{
   EXPECT_TRUE(m_context.resize(100, 50));
   EXPECT_EQ(100u, m_context.depth()->GetDesc().Width);
   EXPECT_FALSE(m_context.resize(0, 50));
   EXPECT_EQ(100u, m_context.width());
}

TEST_F(D3D12ContextTest, FenceValuesGrowAndAreReached)
{
   std::uint64_t last {0};
   for (std::uint32_t frame {0}; frame < 7; ++frame) {
      m_context.beginFrameForSlot(frame % OD3D12Context::k_frameCount);
      EXPECT_EQ(frame % OD3D12Context::k_frameCount, m_context.frameIndex());
      const std::uint64_t value {m_context.closeExecuteAndSignalProduce()};
      EXPECT_GT(value, last);
      last = value;
      m_context.waitForGpu();
      EXPECT_GE(m_context.fence()->GetCompletedValue(), value);
   }
}

// ---------------------------------------------------------------------------------------
// Uploads
// ---------------------------------------------------------------------------------------

TEST_F(D3D12ContextTest, UploadsNeedAnOpenSession)
{
   const std::uint32_t data {7};
   EXPECT_FALSE(m_context.endUpload());
   EXPECT_FALSE(static_cast<bool>(m_context.createBuffer(&data, 4, D3D12_RESOURCE_STATE_GENERIC_READ)));
   EXPECT_FALSE(static_cast<bool>(m_context.createTexture(&data, 1, 1, 4)));
   EXPECT_FALSE(m_context.uploadIntoSubresource(m_context.depth(), 0, &data, 1, 4));
}

TEST_F(D3D12ContextTest, EmptyUploadsAreRefused)
{
   const std::uint32_t data {7};
   ASSERT_TRUE(m_context.beginUpload());
   EXPECT_FALSE(static_cast<bool>(m_context.createBuffer(nullptr, 4, D3D12_RESOURCE_STATE_GENERIC_READ)));
   EXPECT_FALSE(static_cast<bool>(m_context.createBuffer(&data, 0, D3D12_RESOURCE_STATE_GENERIC_READ)));
   EXPECT_FALSE(static_cast<bool>(m_context.createTexture(nullptr, 1, 1, 4)));
   EXPECT_FALSE(static_cast<bool>(m_context.createTexture(&data, 0, 1, 4)));
   EXPECT_FALSE(m_context.uploadIntoSubresource(nullptr, 0, &data, 1, 4));
   EXPECT_TRUE(m_context.endUpload());
}

TEST_F(D3D12ContextTest, AnUploadSessionEndsOnce)
{
   const std::uint32_t data {7};
   ASSERT_TRUE(m_context.beginUpload());
   const auto buffer = m_context.createBuffer(&data, 4, D3D12_RESOURCE_STATE_GENERIC_READ);
   EXPECT_TRUE(static_cast<bool>(buffer));
   EXPECT_TRUE(m_context.endUpload());
   EXPECT_FALSE(m_context.endUpload());
}

// The GPU wants rows aligned to 256 bytes, images have their own stride; both must be met.
TEST_F(D3D12ContextTest, TexturesArriveUnchangedWhateverTheirStride)
{
   for (const std::uint32_t padding : {0u, 4u, 300u}) {
      const auto image = solidImage(5, 3, {10, 20, 30, 255}, padding);
      m_context.beginUpload();
      const auto texture = m_context.createTexture(image.pixels(), 5, 3, image.stride());
      m_context.endUpload();
      const Picture picture {readBack(m_context, texture.get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)};
      for (std::uint32_t y {0}; y < 3; ++y)
         EXPECT_EQ((Pixel {30, 20, 10, 255}), picture.at(4, y));   // the reader labels BGRA bytes as RGBA
   }
}

// An exception between begin and end leaves the session open; the next one has to recover.
// Both buffers stay alive on purpose: the GPU must never copy into a deleted resource.
TEST_F(D3D12ContextTest, AnAbandonedUploadDoesNotBlockTheNext)
{
   const std::uint32_t data {7};
   m_context.beginUpload();
   const auto abandoned = m_context.createBuffer(&data, 4, D3D12_RESOURCE_STATE_GENERIC_READ);

   EXPECT_TRUE(m_context.beginUpload());
   const auto buffer = m_context.createBuffer(&data, 4, D3D12_RESOURCE_STATE_GENERIC_READ);
   EXPECT_TRUE(static_cast<bool>(buffer));
   EXPECT_TRUE(m_context.endUpload());
}

// ---------------------------------------------------------------------------------------
// Render targets
// ---------------------------------------------------------------------------------------

TEST_F(D3D12ContextTest, BeginningASceneClearsTheTarget)
{
   ORenderTargetPool pool;
   pool.declareColor(L"color", DXGI_FORMAT_R8G8B8A8_UNORM);
   pool.rebuild(m_context.device(), 64, 32);
   ORenderTarget* target {pool.find(L"color")};
   ASSERT_NE(nullptr, target);

   constexpr float k_clear[4] {0.0f, 0.0f, 0.0f, 1.0f};
   m_context.beginFrameForSlot(1);
   m_context.beginSceneInto(target->rtv, k_clear);
   m_context.closeExecuteAndSignalProduce();

   EXPECT_EQ((Pixel {0, 0, 0, 255}), readBack(m_context, target->resource.get(), target->state).at(63, 31));
}

TEST_F(D3D12ContextTest, ThePoolBuildsWhatWasDeclared)
{
   ORenderTargetPool pool;
   pool.declareColor(L"a", DXGI_FORMAT_R8_UNORM);
   pool.declareColor(L"b", DXGI_FORMAT_R8_UNORM);
   pool.declareColor(L"b", DXGI_FORMAT_R16G16B16A16_FLOAT);   // the last declaration wins
   pool.rebuild(m_context.device(), 16, 8);

   EXPECT_EQ(DXGI_FORMAT_R8_UNORM, pool.find(L"a")->format);
   EXPECT_EQ(DXGI_FORMAT_R16G16B16A16_FLOAT, pool.find(L"b")->format);
   EXPECT_NE(pool.find(L"a")->rtv.ptr, pool.find(L"b")->rtv.ptr);
   EXPECT_NE(pool.find(L"a")->srv.ptr, pool.find(L"b")->srv.ptr);
}

TEST_F(D3D12ContextTest, ThePoolFindsOnlyBuiltTargets)
{
   ORenderTargetPool pool;
   pool.declareColor(L"a", DXGI_FORMAT_R8_UNORM);
   EXPECT_EQ(nullptr, pool.find(L"a"));   // nothing before the first build
   pool.rebuild(m_context.device(), 16, 8);

   EXPECT_NE(nullptr, pool.find(L"a"));
   EXPECT_EQ(nullptr, pool.find(L"c"));
}

TEST_F(D3D12ContextTest, ThePoolIgnoresImpossibleSizes)
{
   ORenderTargetPool pool;
   pool.declareColor(L"a", DXGI_FORMAT_R8_UNORM);
   pool.rebuild(m_context.device(), 16, 8);
   pool.rebuild(m_context.device(), 0, 8);
   pool.rebuild(nullptr, 32, 32);
   EXPECT_EQ(16u, pool.find(L"a")->resource->GetDesc().Width);
   pool.rebuild(m_context.device(), 32, 32);
   EXPECT_EQ(32u, pool.find(L"a")->resource->GetDesc().Width);
   pool.release();
   EXPECT_EQ(nullptr, pool.find(L"a"));
}

TEST_F(D3D12ContextTest, ThePoolTracksResourceStates)
{
   ORenderTargetPool pool;
   pool.declareColor(L"a", DXGI_FORMAT_R8G8B8A8_UNORM);
   pool.rebuild(m_context.device(), 16, 8);
   EXPECT_EQ(D3D12_RESOURCE_STATE_RENDER_TARGET, pool.find(L"a")->state);

   record([&](ID3D12GraphicsCommandList* list) {
      for (const D3D12_RESOURCE_STATES state : {D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET}) {
         pool.transitionTo(list, L"a", state);
         EXPECT_EQ(state, pool.find(L"a")->state);
      }
      pool.transitionTo(list, L"unknown", D3D12_RESOURCE_STATE_COPY_DEST);
   });
}

// Repeating a state must not record a second barrier; the debug layer would complain.
TEST_F(D3D12ContextTest, TheDepthBufferTracksItsState)
{
   record([this](ID3D12GraphicsCommandList* list) {
      for (const D3D12_RESOURCE_STATES state : {D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE})
         m_context.transitionDepth(list, state);
   });
}

// ---------------------------------------------------------------------------------------
// Descriptor ring
// ---------------------------------------------------------------------------------------

TEST_F(D3D12ContextTest, TheDescriptorRingChecksItsArguments)
{
   OFrameDescriptorRing ring;
   EXPECT_FALSE(ring.initialize(nullptr, 8, 3));
   EXPECT_FALSE(ring.initialize(m_context.device(), 0, 3));
   EXPECT_FALSE(ring.initialize(m_context.device(), 8, 0));
   EXPECT_EQ(0u, ring.perFrameCapacity());
}

TEST_F(D3D12ContextTest, TheDescriptorRingGrowsForALargeModel)
{
   OFrameDescriptorRing ring;
   EXPECT_TRUE(ring.initialize(m_context.device(), 8, 3));
   EXPECT_EQ(8u, ring.perFrameCapacity());
   EXPECT_TRUE(ring.initialize(m_context.device(), 16, 3));
   EXPECT_EQ(16u, ring.perFrameCapacity());
   ring.release();
   EXPECT_EQ(0u, ring.perFrameCapacity());
}

TEST_F(D3D12ContextTest, StagedTablesAreContiguousAndSeparatePerFrame)
{
   OFrameDescriptorRing ring;
   ring.initialize(m_context.device(), 4, 3);
   const D3D12_CPU_DESCRIPTOR_HANDLE sources[2] {m_context.depthSrv(), m_context.depthSrv()};

   record([&](ID3D12GraphicsCommandList* list) {
      ring.beginFrame(list, 0);
      const UINT64 first {ring.stage(sources, 2).ptr};
      EXPECT_EQ(first + 2 * descriptorSize(), ring.stage(sources, 1).ptr);
      EXPECT_EQ(first, ring.stage(sources, 2).ptr);   // does not fit any more: wraps in its own region
      ring.beginFrame(list, 2);
      EXPECT_EQ(first + 8 * descriptorSize(), ring.stage(sources, 1).ptr);
   });
}

// ---------------------------------------------------------------------------------------
// Builders
// ---------------------------------------------------------------------------------------

TEST_F(D3D12ContextTest, RootSignaturesAreBuiltFromAnyMix)
{
   D3D12_STATIC_SAMPLER_DESC sampler {.Filter = D3D12_FILTER_MIN_MAG_MIP_POINT, .MaxLOD = D3D12_FLOAT32_MAX, .ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL};
   sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
   sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
   ORootSigBuilder builder;
   EXPECT_TRUE(static_cast<bool>(builder.build(m_context.device())));   // empty is legal

   // Several tables: their ranges must not move while the parameter list grows.
   for (UINT i {0}; i < 6; ++i)
      builder.addSrvTable(i * 4, 4, D3D12_SHADER_VISIBILITY_PIXEL).addCbv(i, D3D12_SHADER_VISIBILITY_ALL);
   builder.addRootConstants(9, 4, D3D12_SHADER_VISIBILITY_VERTEX).addStaticSampler(sampler);
   EXPECT_TRUE(static_cast<bool>(builder.build(m_context.device())));
   EXPECT_TRUE(static_cast<bool>(builder.build(m_context.device())));   // reusable
}

TEST_F(D3D12ContextTest, PipelinesAreBuiltAndErrorsAreReported)
{
   const auto  signature = ORootSigBuilder {}.build(m_context.device());
   OPsoBuilder builder;
   builder.rootSignature(signature.get()).vertexShader(g_FullscreenVS, sizeof(g_FullscreenVS)).noRenderTargets()
          .depthStencil(DXGI_FORMAT_D32_FLOAT).depthBias(5, 1.5f, 0.1f).sampleCount(1).fillMode(D3D12_FILL_MODE_WIREFRAME);
   EXPECT_TRUE(static_cast<bool>(builder.build(m_context.device())));

   const DXGI_FORMAT formats[2] {DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R8_UNORM};
   builder.renderTargets(formats, 2).disableDepth().alphaBlend().cullMode(D3D12_CULL_MODE_NONE);
   EXPECT_TRUE(static_cast<bool>(builder.build(m_context.device())));
}
