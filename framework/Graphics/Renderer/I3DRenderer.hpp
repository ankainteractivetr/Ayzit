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

#ifndef ANKA_GRAPHICS_RENDERER_I3DRENDERER_HPP
#define ANKA_GRAPHICS_RENDERER_I3DRENDERER_HPP

#include "IRenderer.hpp"
#include "RenderView.hpp"
#include "framework/Graphics/Camera/ICamera.hpp"
#include "framework/Graphics/Model/Model.hpp"

#include <d3d12.h>

#include <cstdint>

namespace anka::Graphics::Renderer
{
   // A real-time 3D renderer: it presents an imported Model into a composition
   // swap chain, viewed through a camera. The drawing API behind it (Direct3D 12
   // here) is hidden — the host drives it through this contract alone.
   //
   // Lifecycle (initialize/deinitialize, inherited) acquires the GPU device, but
   // the surface needs a size, so the first resize() is what truly brings the
   // backend up; every later resize() reshapes it. setModel() uploads geometry
   // and textures to the GPU once; renderFrame() then draws that model from the
   // given camera every frame. swapChain() lets the GUI bind the surface to its
   // SwapChainPanel, the one binding step this backend-neutral layer leaves out.
   class I3DRenderer : public IRenderer
   {
      public:

         virtual ~I3DRenderer() noexcept override = default;

         // Size (or resize) the back buffer to these pixel dimensions, bringing
         // the backend up on the first call. A zero dimension is ignored.
         virtual bool resize(std::uint32_t widthPx, std::uint32_t heightPx) = 0;

         // Upload a model's meshes, textures and skeleton to the GPU, replacing any
         // prior one. An empty model just clears — see clearModel().
         virtual bool setModel(const Model::Model& model) = 0;

         // Release the current model's GPU resources, returning to an empty scene.
         virtual void clearModel(void) = 0;

         // Choose the pose for the next frame: animation clip 'clipIndex' (an index
         // into the model's animations, or < 0 for the static bind pose) sampled at
         // 'timeSeconds' into that clip (looped). Cheap; call it every frame before
         // renderFrame(). Ignored by a model with no skeleton.
         virtual void updateAnimation(int clipIndex, double timeSeconds) = 0;

         // Record the current model (posed by the last updateAnimation()) for one frame,
         // from a per-frame RenderView snapshot -- so the render worker never touches the
         // UI-owned camera. 'backBufferRtv' is the compositor ring slot (LDR) the frame
         // must composite into; the renderer's passes own all intermediate binding and
         // the final pass writes this slot, leaving it in RENDER_TARGET for the D3D11On12
         // compositor. The caller opens the frame (a ring slot) and submits/presents.
         virtual void recordScene(const RenderView& view, D3D12_CPU_DESCRIPTOR_HANDLE backBufferRtv) = 0;
   };
}

#endif // ANKA_GRAPHICS_RENDERER_I3DRENDERER_HPP
