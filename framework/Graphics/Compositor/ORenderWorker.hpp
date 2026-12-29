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

#ifndef ANKA_GRAPHICS_COMPOSITOR_ORENDERWORKER_HPP
#define ANKA_GRAPHICS_COMPOSITOR_ORENDERWORKER_HPP

#include "framework/Graphics/Animation/PlaybackCue.hpp"
#include "framework/Graphics/Renderer/RenderView.hpp"
#include "framework/Graphics/Model/Model.hpp"

#include <cstdint>
#include <memory>

namespace anka::Graphics::Renderer { class O3DRenderer; }
namespace anka::Graphics::D3D12 { class OD3D12Context; }

namespace anka::Graphics::Compositor
{
   class OD2DCompositor;
   class IHudSource;

   // The render thread: the one thread (a std::jthread, MTA) that owns a whole frame --
   // it records + submits the D3D12 scene into the compositor's ring, then has the
   // compositor compose that scene + the HUD with Direct2D and present it. Presenting off
   // the UI thread lets the swap chain itself pace the rate (Present at the vsync interval)
   // instead of the UI's composition tick. It free-runs while the window is active and
   // parks on a condition_variable when it is not. The UI thread pushes per-frame intent (a
   // RenderView snapshot, a playback cue, a pending model, HUD state) through the submit*
   // methods + the shared HUD; the worker consumes the latest under fence-gated ring
   // back-pressure. Resize and teardown quiesce it first (beginReconfigure / stop), so a
   // single thread owns the GPU during a reconfigure. It owns nothing GPU -- it borrows the
   // renderer, context, compositor and HUD (dependency injection) and drives them.
   class ORenderWorker
   {
      public:

         ORenderWorker(anka::Graphics::Renderer::O3DRenderer& renderer,
                       anka::Graphics::D3D12::OD3D12Context& context,
                       OD2DCompositor& compositor,
                       IHudSource& hud);
         ~ORenderWorker() noexcept;

         ORenderWorker(const ORenderWorker&) = delete;
         ORenderWorker& operator=(const ORenderWorker&) = delete;

         // Launch the thread (call once the context + compositor are initialized).
         void start(void);

         // Request stop, wake a parked worker, and join. Idempotent. Call before any
         // GPU teardown so no other thread touches the device.
         void stop(void);

         // The window's active state gates the free-run: inactive => the worker parks
         // (renders nothing) until active again, except to bring a pending model on screen.
         // Set from the GUI's activation events.
         void setWindowActive(bool active);

         // The true render rate: frames the worker actually submits per second, averaged
         // over a short window. Read on the UI thread to drive the HUD's FPS readout. Lock-free.
         double renderFps(void) const;

         // Per-frame intent pushed from the UI thread (latest-wins; the worker reads the
         // most recent). The RenderView is a self-contained snapshot -- no UI-owned
         // camera crosses the thread boundary. The cue carries the playback rate, so the
         // worker poses every frame it draws for that frame's own instant instead of
         // repeating the last pose until the UI thread reports again. A null model clears
         // the scene.
         void submitView(const anka::Graphics::Renderer::RenderView& view);
         void submitAnimation(const anka::Graphics::Animation::PlaybackCue& cue);
         void submitModel(std::shared_ptr<const anka::Graphics::Model::Model> model);

         // True from submitModel until a frame drawn with that model has been presented
         // (covers the GPU upload, which can take a while on a large model). Lock-free.
         bool modelPending(void) const;

         // Resize / device reconfigure handshake (UI thread): beginReconfigure() pauses
         // the worker and blocks until it has parked, so the caller can rebuild the ring
         // + swap chain as the sole GPU owner; endReconfigure() resumes it.
         void beginReconfigure(void);
         void endReconfigure(void);

         // True once the worker has caught a device-removed error and exited.
         bool deviceRemoved(void) const;

      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_COMPOSITOR_ORENDERWORKER_HPP
