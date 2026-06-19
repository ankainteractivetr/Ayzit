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

#ifndef ANKA_GRAPHICS_RENDERER_OLIGHTINGPASS_HPP
#define ANKA_GRAPHICS_RENDERER_OLIGHTINGPASS_HPP

#include "framework/Graphics/Renderer/IRenderPass.hpp"

#include <memory>

namespace anka::Graphics::Renderer
{
   // The deferred lighting pass: a fullscreen triangle that reads the G-buffer + shared
   // depth, reconstructs each pixel's world position from depth and the inverse view-
   // projection, and shades it with Cook-Torrance PBR (one directional light + a flat
   // ambient term; image-based lighting and shadows join in later phases). It owns the
   // root signature + pipeline state and the per-frame lighting constant buffer; it reads
   // the G-buffer the geometry pass filled (sampled through the frame descriptor ring) and
   // writes the LDR ring slot directly. learnopengl "Deferred Shading" + "PBR".
   class OLightingPass final : public IRenderPass
   {
      public:

         OLightingPass();
         ~OLightingPass() noexcept override;

         OLightingPass(const OLightingPass&) = delete;
         OLightingPass& operator=(const OLightingPass&) = delete;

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

#endif // ANKA_GRAPHICS_RENDERER_OLIGHTINGPASS_HPP
