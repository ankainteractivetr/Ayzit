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

#ifndef ANKA_GRAPHICS_RENDERER_IRENDERPASS_HPP
#define ANKA_GRAPHICS_RENDERER_IRENDERPASS_HPP

#include <cstdint>

namespace anka::Graphics::Renderer
{
   struct OPassContext;

   // One stage of a frame -- geometry, shadow depth, skybox, tone-map, bloom, SSAO,
   // anti-aliasing. A pass owns its own pipeline state(s) and any device resources it
   // needs, and reads/writes named targets through the shared OPassContext. The whole
   // renderer is an ordered list of these (see ORenderPassChain), so a new feature is
   // one new pass plus one line that adds it -- the single extension seam.
   //
   // Lifecycle the chain drives in order: build() once (create device resources, must
   // be idempotent); onResize() when the surface changes; execute() every frame for an
   // enabled pass; releaseDevice() before the device is torn down (or re-build()).
   class IRenderPass
   {
      public:

         virtual ~IRenderPass() noexcept = default;

         // A stable identifier for host toggles and diagnostics (e.g. L"Geometry").
         virtual const wchar_t* name(void) const = 0;

         // Create this pass's device resources (pipeline state, constant buffers).
         // Idempotent: a second call on an already-built pass is a no-op. False on
         // failure. Only context.ctx is valid here (the per-frame fields are null).
         virtual bool build(OPassContext& context) = 0;

         // React to a new surface size, resizing any size-dependent resources the
         // pass owns. A pass with none (geometry into the back buffer) does nothing.
         virtual void onResize(OPassContext& context, std::uint32_t widthPx, std::uint32_t heightPx) = 0;

         // Record this pass's commands into the open frame's command list.
         virtual void execute(OPassContext& context) = 0;

         // Drop every device resource, leaving the pass re-buildable. Called after a
         // GPU drain and before the device is destroyed, so teardown stays ordered.
         virtual void releaseDevice(void) = 0;

         // A disabled pass is skipped by the chain's execute(), without being removed.
         virtual bool isEnabled(void) const = 0;
         virtual void setEnabled(bool enabled) = 0;
   };
}

#endif // ANKA_GRAPHICS_RENDERER_IRENDERPASS_HPP
