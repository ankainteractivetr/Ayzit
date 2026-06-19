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

#ifndef ANKA_GRAPHICS_D3D12_OD3D12CONTEXT_HPP
#define ANKA_GRAPHICS_D3D12_OD3D12CONTEXT_HPP

#include "framework/Core/Object/IObject.hpp"

#include <d3d12.h>
#include <dxgi1_6.h>
#include <winrt/base.h>

#include <cstdint>
#include <memory>
#include <mutex>

namespace anka::Graphics::D3D12
{
   // The Direct3D 12 device — the 3D counterpart to the Direct2D graphics resource
   // keeper. It owns the durable GPU plumbing (device, command queue, the depth target
   // + its descriptor heap, one command allocator per ring slot, and the produce fence)
   // and offers two services to the render worker that draws on top of it:
   //
   //   * a frame boundary — beginFrameForSlot() opens the list against a ring slot,
   //     beginSceneInto() binds + clears that slot's RTV, closeExecuteAndSignalProduce()
   //     submits + signals (the caller holds submissionMutex());
   //   * an upload session — beginUpload()/createBuffer()/createTexture()/
   //     endUpload() stage CPU data into GPU-resident resources on one submit.
   //
   // It does NOT present and owns no swap chain or scene-target ring: the Direct2D
   // compositor owns those, consumes the ring via D3D11On12, and presents. A singleton,
   // matching the framework's other graphics services.
   class OD3D12Context final : public anka::Core::Object::IObject
   {
      public:

         // The in-flight depth = the scene-target ring depth: one command allocator +
         // one per-frame constants region per ring slot (see OSharedFrameRing::k_count).
         static constexpr std::uint32_t k_frameCount {3};

         static OD3D12Context& getInstance();

         OD3D12Context(const OD3D12Context&) = delete;
         OD3D12Context(OD3D12Context&&) noexcept = delete;

         ~OD3D12Context() noexcept override;

         OD3D12Context& operator=(const OD3D12Context&) = delete;
         OD3D12Context& operator=(OD3D12Context&&) noexcept = delete;

         //
         // IObject overrides
         //

         const std::wstring& getName(void) const override;
         void                setName(const std::wstring& name) override;

         std::uint64_t getId(void) const override;

         //
         // Lifecycle (idempotent: re-initialize / double-deinitialize are no-ops)
         //

         bool initialize(std::uint32_t widthPx, std::uint32_t heightPx);
         bool deinitialize(void);
         bool isInitialized(void) const;

         // Recreate the back buffers and depth target at a new pixel size. Waits
         // for the GPU to drain first, so no in-flight frame references the old
         // targets. A zero dimension is ignored (a minimized panel reports 0).
         bool resize(std::uint32_t widthPx, std::uint32_t heightPx);

         //
         // Frame boundary (driven by the render worker thread)
         //

         // Open the frame's command list against ring slot 'slot' (resets that slot's
         // allocator). The worker fence-gates the slot via the ring before calling this.
         void beginFrameForSlot(std::uint32_t slot);

         // Bind + clear an offscreen render target (a ring slot, passed by RTV) + depth,
         // and set the full-surface viewport. Call after beginFrameForSlot().
         void beginSceneInto(D3D12_CPU_DESCRIPTOR_HANDLE rtv, const float clearColor[4]);

         // Set the viewport + scissor to the full surface on the open command list. The
         // deferred passes (G-buffer, fullscreen) call this after binding their targets.
         void setFullViewport(void);

         // Barrier the shared depth buffer into 'newState' iff it is not already there,
         // tracking the state (the G-buffer pass wants DEPTH_WRITE, the lighting/SSAO
         // passes PIXEL_SHADER_RESOURCE; a fixed pass order makes this hand-tracking safe).
         void transitionDepth(ID3D12GraphicsCommandList* cmd, D3D12_RESOURCE_STATES newState);

         // Close + submit the scene command list and signal the produce fence; returns
         // the produce value (carried in the frame ticket). NO present. The caller MUST
         // hold submissionMutex() so this serializes against the compositor's submit.
         std::uint64_t closeExecuteAndSignalProduce(void);

         // The mutex serializing every command-queue submission: the render worker's scene
         // produce and its compose pass (both now on the worker). Held only around submissions.
         std::mutex& submissionMutex(void);

         // Block until the GPU has finished every submitted command. Call only while the
         // worker is parked/joined (resize, teardown), so it cannot race a worker submit.
         void waitForGpu(void);

         //
         // Upload session — stage CPU data into GPU-resident resources
         //

         bool beginUpload(void);

         // A DEFAULT-heap buffer holding 'bytes' copied from 'data', left in
         // 'finalState' (VERTEX_AND_CONSTANT_BUFFER or INDEX_BUFFER). Empty on
         // failure or outside an upload session.
         winrt::com_ptr<ID3D12Resource> createBuffer(const void* data, std::uint64_t bytes,
                                                     D3D12_RESOURCE_STATES finalState);

         // A single-mip BGRA texture from top-down pixels ('srcStride' bytes per
         // row), left in PIXEL_SHADER_RESOURCE. Empty on failure.
         winrt::com_ptr<ID3D12Resource> createTexture(const void* bgra, std::uint32_t width,
                                                      std::uint32_t height, std::uint32_t srcStride);

         // Copy top-down BGRA pixels ('srcStride' bytes/row) into one subresource of an
         // existing resource (e.g. a cubemap face = subresource index). No barrier -- the
         // caller created 'dst' (in COPY_DEST) and owns its final transition. False
         // outside a session. Pair with barrierUpload() before endUpload().
         bool uploadIntoSubresource(ID3D12Resource* dst, std::uint32_t subresource,
                                    const void* bgra, std::uint32_t height, std::uint32_t srcStride);

         // Record a barrier into the open upload list (e.g. a filled cubemap COPY_DEST ->
         // PIXEL_SHADER_RESOURCE before endUpload()).
         void barrierUpload(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after);

         bool endUpload(void);

         //
         // Accessors for the renderer that draws on top
         //

         ID3D12Device*              device(void) const;
         ID3D12GraphicsCommandList* commandList(void) const;   // valid within a frame
         std::uint32_t              frameIndex(void) const;     // current frame-in-flight slot

         DXGI_FORMAT backBufferFormat(void) const;
         DXGI_FORMAT depthFormat(void) const;        // the DSV / PSO format (D32_FLOAT)
         DXGI_FORMAT depthSrvFormat(void) const;     // the SRV view format (R32_FLOAT)

         // The shared depth buffer the deferred passes sample (SSAO, lighting). It is
         // created SRV-capable (typeless resource, typed DSV + SRV). depthDsv() binds it
         // as a depth target; depthSrv() is a non-shader-visible R32_FLOAT view a pass
         // copies into the frame descriptor ring to sample it.
         ID3D12Resource*             depth(void) const;
         D3D12_CPU_DESCRIPTOR_HANDLE depthDsv(void) const;
         D3D12_CPU_DESCRIPTOR_HANDLE depthSrv(void) const;

         // The current surface size (a pass sizes its offscreen targets from this).
         std::uint32_t width(void) const;
         std::uint32_t height(void) const;

         //
         // Accessors for the Direct2D compositor that consumes the rendered scene
         // (via D3D11On12) and owns the presentation swap chain.
         //

         ID3D12CommandQueue* queue(void) const;
         ID3D12Fence*        fence(void) const;

      private:

         // Singleton COTOR
         OD3D12Context();

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_D3D12_OD3D12CONTEXT_HPP
