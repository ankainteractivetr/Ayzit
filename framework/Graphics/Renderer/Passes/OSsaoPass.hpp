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

#ifndef ANKA_GRAPHICS_RENDERER_OSSAOPASS_HPP
#define ANKA_GRAPHICS_RENDERER_OSSAOPASS_HPP

#include "framework/Graphics/Renderer/IRenderPass.hpp"

#include <memory>

namespace anka::Graphics::Renderer
{
   // The screen-space ambient occlusion pass: from the G-buffer depth + normal it
   // estimates a per-pixel occlusion factor (hemisphere kernel sampling), then blurs it
   // to remove the rotation-noise tiling; the lighting pass multiplies its ambient term
   // by the result (learnopengl "SSAO", RTR4 §11.3.5). It owns the two pipeline states,
   // the per-frame SSAO constant buffer (kernel + matrices), and the small tiled rotation-
   // noise texture (built once, size-independent). Runs after the G-buffer, before
   // lighting; writes the two shared SSAO targets.
   class OSsaoPass final : public IRenderPass
   {
      public:

         OSsaoPass();
         ~OSsaoPass() noexcept override;

         OSsaoPass(const OSsaoPass&) = delete;
         OSsaoPass& operator=(const OSsaoPass&) = delete;

         const wchar_t* name(void) const override;

         bool build(OPassContext& context) override;
         void onResize(OPassContext& context, std::uint32_t widthPx, std::uint32_t heightPx) override;
         void execute(OPassContext& context) override;
         void releaseDevice(void) override;

         bool isEnabled(void) const override;
         void setEnabled(bool enabled) override;

      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_RENDERER_OSSAOPASS_HPP
