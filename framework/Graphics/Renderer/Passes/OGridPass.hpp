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

#ifndef ANKA_GRAPHICS_RENDERER_OGRIDPASS_HPP
#define ANKA_GRAPHICS_RENDERER_OGRIDPASS_HPP

#include "framework/Graphics/Renderer/IRenderPass.hpp"

#include <memory>

namespace anka::Graphics::Renderer
{
   // The ground-grid pass: a fullscreen pass after the skybox that draws an Unreal-style
   // infinite grid on the world plane y = view.groundY. It intersects each pixel's view
   // ray with that plane, discards pixels the model occludes (scene depth nearer than the
   // hit), draws anti-aliased grid lines that fade with distance, and samples the shared
   // shadow map so the model casts a soft gray shadow onto the floor. Alpha-blended over
   // the HDR scene; honors the view's showGrid toggle. Owns its root signature, pipeline
   // and a small per-frame constant buffer; reads depth + the shadow map from the context.
   class OGridPass final : public IRenderPass
   {
      public:

         OGridPass();
         ~OGridPass() noexcept override;

         OGridPass(const OGridPass&) = delete;
         OGridPass& operator=(const OGridPass&) = delete;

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

#endif // ANKA_GRAPHICS_RENDERER_OGRIDPASS_HPP
