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
#include "O3DRenderer.hpp"
#include "ORenderPassChain.hpp"
#include "OPassContext.hpp"
#include "RenderView.hpp"
#include "LightSet.hpp"
#include "RenderTargets.hpp"
#include "OIblBaker.hpp"
#include "Passes/OGBufferPass.hpp"
#include "Passes/OSsaoPass.hpp"
#include "Passes/OLightingPass.hpp"
#include "Passes/OSkyboxPass.hpp"
#include "Passes/OGridPass.hpp"
#include "Passes/OBloomPass.hpp"
#include "Passes/OTonemapResolvePass.hpp"
#include "framework/Graphics/D3D12/OD3D12Context.hpp"
#include "framework/Graphics/D3D12/ORenderTargetPool.hpp"
#include "framework/Graphics/D3D12/OFrameDescriptorRing.hpp"
#include "framework/Core/Object/ObjectIdentity.hpp"

#include <DirectXMath.h>

#include <memory>

using namespace anka::Graphics::Renderer;
using namespace anka::Graphics::D3D12;
using namespace anka::Core::Object;
using namespace DirectX;

using ModelData = anka::Graphics::Model::Model;


// -----------------------------------------------------------------------------
// O3DRenderer::Impl Definition
// -----------------------------------------------------------------------------
//
// The orchestrator. It owns the device-neutral scene state (the camera-derived
// RenderView and the LightSet) and the ordered pass chain that draws the frame.
// Each pass owns its own pipeline + resources; the renderer only opens the frame,
// fills the per-frame view, walks the chain and presents. The model + animation
// requests are forwarded to the geometry pass that owns them.
struct O3DRenderer::Impl
{
   // The per-frame floor for the shared descriptor ring: headroom for the per-draw texture
   // tables the G-buffer stages plus the fullscreen passes' tables. setModel() grows the
   // ring past this when a heavy model needs more, so the ring never wraps mid-frame and
   // clobbers a draw's table (silent texture corruption on CAD/arch imports with hundreds
   // of submeshes -- 6 slots/draw overruns 4096 at ~680 draws).
   static constexpr std::uint32_t k_descriptorsPerFrame {4096};

   // The descriptors the fullscreen passes stage per frame on top of the G-buffer draws:
   // SSAO 4 + lighting 9 + skybox 2 + grid 3 + bloom 5 + tonemap 2, with slack. Added to
   // the geometry pass's worst case when sizing the ring for a loaded model.
   static constexpr std::uint32_t k_fullscreenDescriptorSlack {64};

   ObjectIdentity       m_identity {L"Direct3D12RendererObject"};
   ORenderPassChain     m_chain;
   ORenderTargetPool    m_targets;       // the G-buffer + post targets the passes share
   OFrameDescriptorRing m_descriptors;   // the one shader-visible heap the frame binds
   OIblBaker            m_ibl;           // the baked environment + IBL resources
   OGBufferPass*        m_geometry {nullptr};   // observer; the chain owns it
   RenderView           m_view;
   LightSet             m_lights;
   bool                 m_chainBuilt {false};

   Impl()
   {
      declareTargets();

      auto geometry = std::make_unique<OGBufferPass>();
      m_geometry = geometry.get();
      m_chain.add(std::move(geometry));
      m_chain.add(std::make_unique<OSsaoPass>());
      m_chain.add(std::make_unique<OLightingPass>());
      m_chain.add(std::make_unique<OSkyboxPass>());
      m_chain.add(std::make_unique<OGridPass>());   // floor grid over the sky, before bloom
      m_chain.add(std::make_unique<OBloomPass>());
      m_chain.add(std::make_unique<OTonemapResolvePass>());
   }

   // The offscreen targets the deferred chain renders into (the pool recreates them at
   // each resize): the three G-buffer targets, the SSAO pair, the linear HDR scene, and
   // the two bloom ping-pong targets.
   void declareTargets(void)
   {
      m_targets.declareColor(k_gAlbedoAoTarget, k_gAlbedoAoFormat);
      m_targets.declareColor(k_gNormalRoughTarget, k_gNormalRoughFormat);
      m_targets.declareColor(k_gEmissiveMetalTarget, k_gEmissiveMetalFormat);
      m_targets.declareColor(k_ssaoRawTarget, k_ssaoFormat);
      m_targets.declareColor(k_ssaoBlurTarget, k_ssaoFormat);
      m_targets.declareColor(k_hdrSceneTarget, k_hdrSceneFormat);
      m_targets.declareColor(k_bloomATarget, k_bloomFormat);
      m_targets.declareColor(k_bloomBTarget, k_bloomFormat);
   }

   //
   // IObject delegation + collaborator
   //

   const std::wstring& getObjectName(void) const
   {
      return m_identity.name();
   }

   void setObjectName(const std::wstring& name)
   {
      m_identity.setName(name);
   }

   std::uint64_t getObjectId(void) const
   {
      return m_identity.id();
   }

   OD3D12Context& ctx(void) const
   {
      return OD3D12Context::getInstance();
   }

   //
   // Pass-context assembly
   //

   // For build() / onResize(): the device-side collaborators are valid (no open frame).
   OPassContext setupContext(void)
   {
      OPassContext context {};
      context.ctx         = &ctx();
      context.targets     = &m_targets;
      context.descriptors = &m_descriptors;
      context.ibl         = &m_ibl;
      context.width       = ctx().width();
      context.height      = ctx().height();
      return context;
   }

   // For execute(): the open frame's command list, its index, the scene data, and the
   // ring slot (LDR) the frame composites into.
   OPassContext frameContext(D3D12_CPU_DESCRIPTOR_HANDLE backBufferRtv)
   {
      OPassContext context {};
      context.ctx           = &ctx();
      context.cmd           = ctx().commandList();
      context.frameIndex    = ctx().frameIndex();
      context.view          = &m_view;
      context.lights        = &m_lights;
      context.backBufferRtv = backBufferRtv;
      context.width         = ctx().width();
      context.height        = ctx().height();
      context.targets       = &m_targets;
      context.descriptors   = &m_descriptors;
      context.ibl           = &m_ibl;
      return context;
   }

   //
   // Lifecycle
   //

   bool buildChain(void)
   {
      if (m_chainBuilt)
         return true;

      OPassContext context = setupContext();
      if (!m_chain.build(context))
         return false;

      m_descriptors.initialize(ctx().device(), k_descriptorsPerFrame, OD3D12Context::k_frameCount);
      bakeEnvironment();
      m_chainBuilt = true;
      return true;
   }

   // Bake the environment cubemap once (size-independent) from the FIXED sun direction,
   // so the procedural sky's sun disk lines up with the directional sun the lighting pass
   // uses -- the worker is not yet running, so the queue is free.
   void bakeEnvironment(void)
   {
      const float sun[3] {k_sunDirection.x, k_sunDirection.y, k_sunDirection.z};
      m_ibl.build(ctx(), sun);
   }

   bool bringUp(std::uint32_t width, std::uint32_t height)
   {
      if (!ctx().initialize(width, height))
         return false;

      try {
         if (!buildChain())
            return false;

         m_targets.rebuild(ctx().device(), width, height);
      } catch (const winrt::hresult_error&) {
         return false;
      }
      return true;
   }

   bool resize(std::uint32_t width, std::uint32_t height)
   {
      if (width == 0 || height == 0)
         return false;

      if (!ctx().isInitialized())
         return bringUp(width, height);

      if (!ctx().resize(width, height))
         return false;

      m_targets.rebuild(ctx().device(), width, height);
      OPassContext context = setupContext();
      m_chain.onResize(context, width, height);
      return true;
   }

   bool setModel(const ModelData& model)
   {
      if (!m_chainBuilt || !m_geometry->setModel(ctx(), model))
         return false;

      growDescriptorRingForModel();
      return true;
   }

   // The descriptors this model needs per frame: every G-buffer draw's texture table plus
   // the fullscreen passes' fixed slack.
   std::uint32_t requiredDescriptorsPerFrame(void) const
   {
      return m_geometry->descriptorBudget() + k_fullscreenDescriptorSlack;
   }

   // Re-size the shared ring up to the loaded model's worst case so reserve() never wraps a
   // table an earlier draw still references. Only grows (the floor covers typical models),
   // and runs here on the worker between frames -- waitForGpu drains any frame on the old
   // heap before it is recycled, since the worker is the only submitter. If the larger heap
   // can't be allocated, fall back to the floor so the ring is never left null (a wrap is
   // recoverable; a null heap crashes the next beginFrame).
   void growDescriptorRingForModel(void)
   {
      const std::uint32_t needed = requiredDescriptorsPerFrame();
      if (needed <= m_descriptors.perFrameCapacity())
         return;

      ctx().waitForGpu();
      if (!m_descriptors.initialize(ctx().device(), needed, OD3D12Context::k_frameCount))
         m_descriptors.initialize(ctx().device(), k_descriptorsPerFrame, OD3D12Context::k_frameCount);
   }

   void clearModel(void)
   {
      m_geometry->clearModel(ctx());
   }

   void updateAnimation(int clipIndex, double timeSeconds)
   {
      m_geometry->updateAnimation(clipIndex, timeSeconds);
   }

   // Record the scene for this ring slot from a RenderView snapshot. The worker brackets
   // this with beginFrameForSlot / closeExecuteAndSignalProduce; the pass chain owns all
   // render-target binding (the final pass writes 'backBufferRtv'). This only fills the
   // open command list and never touches the UI-owned camera.
   void recordScene(const RenderView& view, D3D12_CPU_DESCRIPTOR_HANDLE backBufferRtv)
   {
      if (!m_chainBuilt)
         return;

      m_view = view;

      OPassContext context = frameContext(backBufferRtv);
      m_descriptors.beginFrame(context.cmd, context.frameIndex);
      m_chain.execute(context);
   }

   bool deinitialize(void)
   {
      ctx().waitForGpu();
      m_chain.releaseDevice();
      m_targets.release();
      m_descriptors.release();
      m_ibl.release();
      m_chainBuilt = false;
      return ctx().deinitialize();
   }
};


// -----------------------------------------------------------------------------
// O3DRenderer Implementation
// -----------------------------------------------------------------------------
O3DRenderer::O3DRenderer() :
   m_pImpl {std::make_unique<Impl>()}
{
   // Touch the context singleton now so it is constructed before this renderer and
   // therefore destroyed after it -- the passes hold references into context-owned
   // GPU resources, so the context must outlive them. Without this, the reverse-order
   // teardown of function-local statics would free the context first.
   OD3D12Context::getInstance();
}
// -----------------------------------------------------------------------------
O3DRenderer::~O3DRenderer() noexcept
{
   m_pImpl->deinitialize();
}
// -----------------------------------------------------------------------------
O3DRenderer& O3DRenderer::getInstance()
{
   static O3DRenderer s_instance;
   return s_instance;
}
// -----------------------------------------------------------------------------
const std::wstring& O3DRenderer::getName(void) const
{
   return m_pImpl->getObjectName();
}
// -----------------------------------------------------------------------------
void O3DRenderer::setName(const std::wstring& name)
{
   m_pImpl->setObjectName(name);
}
// -----------------------------------------------------------------------------
std::uint64_t O3DRenderer::getId(void) const
{
   return m_pImpl->getObjectId();
}
// -----------------------------------------------------------------------------
bool O3DRenderer::initialize(void)
{
   return true;   // the backend is brought up on the first resize(), which has a size
}
// -----------------------------------------------------------------------------
bool O3DRenderer::deinitialize(void)
{
   return m_pImpl->deinitialize();
}
// -----------------------------------------------------------------------------
bool O3DRenderer::resize(std::uint32_t widthPx, std::uint32_t heightPx)
{
   return m_pImpl->resize(widthPx, heightPx);
}
// -----------------------------------------------------------------------------
bool O3DRenderer::setModel(const Model::Model& model)
{
   return m_pImpl->setModel(model);
}
// -----------------------------------------------------------------------------
void O3DRenderer::clearModel(void)
{
   m_pImpl->clearModel();
}
// -----------------------------------------------------------------------------
void O3DRenderer::updateAnimation(int clipIndex, double timeSeconds)
{
   m_pImpl->updateAnimation(clipIndex, timeSeconds);
}
// -----------------------------------------------------------------------------
void O3DRenderer::recordScene(const RenderView& view, D3D12_CPU_DESCRIPTOR_HANDLE backBufferRtv)
{
   m_pImpl->recordScene(view, backBufferRtv);
}
// -----------------------------------------------------------------------------
