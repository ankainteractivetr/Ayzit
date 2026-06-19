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

#ifndef ANKA_GRAPHICS_RENDERER_OTONEMAPRESOLVEPASS_HPP
#define ANKA_GRAPHICS_RENDERER_OTONEMAPRESOLVEPASS_HPP

#include "framework/Graphics/Renderer/IRenderPass.hpp"

#include <memory>

namespace anka::Graphics::Renderer
{
   // The final resolve pass: a fullscreen triangle that reads the linear HDR scene,
   // tone-maps it (ACES filmic), gamma-corrects it to sRGB, and applies FXAA as the
   // custom anti-aliasing resolve, writing the LDR ring slot the compositor presents.
   // It owns the root signature + pipeline state and the small per-frame constant buffer
   // (the viewport texel size FXAA needs + the exposure). Being the last pass, it leaves
   // the ring slot in RENDER_TARGET for the D3D11On12 compositor. learnopengl "HDR" +
   // "Bloom" + "Anti Aliasing", RTR4 §5.4 / §8.
   class OTonemapResolvePass final : public IRenderPass
   {
      public:

         OTonemapResolvePass();
         ~OTonemapResolvePass() noexcept override;

         OTonemapResolvePass(const OTonemapResolvePass&) = delete;
         OTonemapResolvePass& operator=(const OTonemapResolvePass&) = delete;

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

#endif // ANKA_GRAPHICS_RENDERER_OTONEMAPRESOLVEPASS_HPP
