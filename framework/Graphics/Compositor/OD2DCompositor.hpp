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

#ifndef ANKA_GRAPHICS_COMPOSITOR_OD2DCOMPOSITOR_HPP
#define ANKA_GRAPHICS_COMPOSITOR_OD2DCOMPOSITOR_HPP

#include "ICompositor.hpp"

#include <cstdint>
#include <memory>

struct ID3D12Fence;

namespace anka::Graphics::Compositor
{
   class OSharedFrameRing;
   class OFrameMailbox;

   // The Direct2D-over-D3D11On12 compositor. It builds a composition swap chain over
   // the D3D12 context's command queue, wraps the swap chain's back buffers as
   // Direct2D targets and the renderer's offscreen scene target as a Direct2D source
   // (through OD3D11On12Bridge), and each frame draws the scene + the HUD into the
   // current back buffer and presents. It pulls the device, queue, fence and scene
   // target from OD3D12Context. A singleton, matching the framework's graphics
   // services; the GUI binds its swap chain to the SwapChainPanel.
   class OD2DCompositor final : public ICompositor
   {
      public:

         static OD2DCompositor& getInstance();

         OD2DCompositor(const OD2DCompositor&) = delete;
         OD2DCompositor(OD2DCompositor&&) noexcept = delete;

         ~OD2DCompositor() noexcept override;

         OD2DCompositor& operator=(const OD2DCompositor&) = delete;
         OD2DCompositor& operator=(OD2DCompositor&&) noexcept = delete;

         //
         // ICompositor overrides
         //

         bool initialize(std::uint32_t widthPx, std::uint32_t heightPx) override;
         void deinitialize(void) override;
         bool resize(std::uint32_t widthPx, std::uint32_t heightPx) override;
         void composeAndPresent(IHudSource& hud) override;
         IDXGISwapChain1* swapChain(void) const override;

         //
         // The shared producer/consumer channel for the render worker (the producer):
         // the scene-target ring it renders into, the latest-wins mailbox it publishes
         // to, the read fence its back-pressure polls, and the resize generation it
         // stamps onto each ticket (the consumer composes only the current generation).
         //

         OSharedFrameRing& ring(void);
         OFrameMailbox&    mailbox(void);
         ID3D12Fence*      readFence(void) const;
         std::uint64_t     generation(void) const;

         // VSYNC: on -> present() paces with Present(1) (the driver's vblank); off -> present()
         // uses Present(0) and presentReady() spaces presents off a clock. Set live, read lock-free.
         void          setVsync(bool enabled);

         // Whether the render thread should present this loop. VSYNC on: always true (Present(1)
         // then paces it); off: true when the next frame is due, one per display refresh (60 a second at least).
         bool          presentReady(void);

         // Apply the panel's DPI composition transform to the swap chain (UI thread). Serialized
         // internally against the worker's Present so the two swap-chain calls never overlap.
         void          setTransform(float scaleX, float scaleY);

         // True once a present/compose hit a lost device. The UI polls this to stop the
         // render loop (and recover) rather than re-enter compose on a dead device.
         bool deviceRemoved(void) const;

      private:

         // Singleton COTOR
         OD2DCompositor();

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_COMPOSITOR_OD2DCOMPOSITOR_HPP
