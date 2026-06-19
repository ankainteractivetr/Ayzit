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

#ifndef ANKA_GRAPHICS_RENDERER_OSKYBOXPASS_HPP
#define ANKA_GRAPHICS_RENDERER_OSKYBOXPASS_HPP

#include "framework/Graphics/Renderer/IRenderPass.hpp"

#include <memory>

namespace anka::Graphics::Renderer
{
   // The skybox pass: a fullscreen pass that fills the background (the pixels the
   // G-buffer left empty) with the baked environment cubemap, sampled along each
   // pixel's reconstructed view ray (learnopengl "Cubemaps"). It runs after lighting,
   // writing into the same HDR scene target, and discards pixels that hold geometry so
   // the lit model shows through. Owns its root signature + pipeline state + a small
   // per-frame constant buffer; reads the environment cubemap from the shared IBL baker
   // and the depth from the context.
   class OSkyboxPass final : public IRenderPass
   {
      public:

         OSkyboxPass();
         ~OSkyboxPass() noexcept override;

         OSkyboxPass(const OSkyboxPass&) = delete;
         OSkyboxPass& operator=(const OSkyboxPass&) = delete;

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

#endif // ANKA_GRAPHICS_RENDERER_OSKYBOXPASS_HPP
