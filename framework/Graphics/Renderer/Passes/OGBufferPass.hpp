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

#ifndef ANKA_GRAPHICS_RENDERER_OGBUFFERPASS_HPP
#define ANKA_GRAPHICS_RENDERER_OGBUFFERPASS_HPP

#include "framework/Graphics/Renderer/IRenderPass.hpp"
#include "framework/Graphics/Model/Model.hpp"

#include <memory>

namespace anka::Graphics::D3D12 { class OD3D12Context; }

namespace anka::Graphics::Renderer
{
   // The deferred geometry pass: draws the loaded model with linear-blend skinning into
   // the three-target G-buffer (albedo + occlusion, world normal + roughness, emissive +
   // metallic) plus the shared depth, applying normal mapping per pixel. It owns the
   // root signature + pipeline state (an MRT PSO built through the D3D12 builders), the
   // uploaded mesh buffers, a non-shader-visible source heap of the model + default
   // texture SRVs (the frame descriptor ring assembles per-draw five-texture tables from
   // it), the per-frame frame / object / bone constant buffers, and the skeleton +
   // animation sampler that pose the model each frame. The deferred lighting pass reads
   // the G-buffer it fills. build() stands the pipeline up; setModel() uploads geometry;
   // execute() binds + clears the G-buffer and records the draws.
   class OGBufferPass final : public IRenderPass
   {
      public:

         OGBufferPass();
         ~OGBufferPass() noexcept override;

         OGBufferPass(const OGBufferPass&) = delete;
         OGBufferPass& operator=(const OGBufferPass&) = delete;

         //
         // IRenderPass overrides
         //

         const wchar_t* name(void) const override;

         bool build(OPassContext& context) override;
         void onResize(OPassContext& context, std::uint32_t widthPx, std::uint32_t heightPx) override;
         void execute(OPassContext& context) override;
         void releaseDevice(void) override;

         bool isEnabled(void) const override;
         void setEnabled(bool enabled) override;

         //
         // Geometry-specific (driven by the orchestrator, outside the per-frame walk)
         //

         // Upload a model's meshes, textures and skeleton to the GPU, replacing any
         // prior one. An empty model just clears. False if the pipeline is not built
         // or the upload fails. Uses the context's upload session + device.
         bool setModel(anka::Graphics::D3D12::OD3D12Context& context, const Model::Model& model);

         // Release the current model's GPU resources, returning to an empty scene.
         void clearModel(anka::Graphics::D3D12::OD3D12Context& context);

         // Choose the pose for the next frame: clip 'clipIndex' (< 0 = bind pose) at
         // 'timeSeconds'. Cheap; call before execute(). Ignored by a rig-less model.
         void updateAnimation(int clipIndex, double timeSeconds);

         // The descriptor-ring slots this pass stages per frame at worst: one texture table
         // (TextureSlot::Count slots) per draw. The renderer adds the fullscreen passes'
         // slack and sizes the shared ring so reserve() never wraps mid-frame.
         std::uint32_t descriptorBudget(void) const;

      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_RENDERER_OGBUFFERPASS_HPP
