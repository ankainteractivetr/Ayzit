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

#ifndef ANKA_GRAPHICS_RENDERER_OIBLBAKER_HPP
#define ANKA_GRAPHICS_RENDERER_OIBLBAKER_HPP

#include <d3d12.h>

#include <memory>

namespace anka::Graphics::D3D12 { class OD3D12Context; }

namespace anka::Graphics::Renderer
{
   // Bakes the image-based-lighting environment once and owns its resources. Step A
   // renders a procedural HDR sky into an environment cubemap (six faces) the skybox
   // pass samples; later steps add the irradiance + prefiltered-specular cubemaps and
   // the BRDF integration LUT the lighting pass uses (learnopengl "IBL", RTR4 §10.5).
   // Everything here is size-independent, so it is baked exactly once at build time via
   // a one-shot command list (the worker is not yet running), and exposed to the passes
   // as non-shader-visible SRVs they copy into the frame descriptor ring. Owned by the
   // renderer and handed to passes through OPassContext.
   class OIblBaker
   {
      public:

         OIblBaker();
         ~OIblBaker() noexcept;

         OIblBaker(const OIblBaker&) = delete;
         OIblBaker& operator=(const OIblBaker&) = delete;

         // Create + bake the environment (idempotent: a second call is a no-op). The
         // sun direction (toward the light) orients the procedural sky's sun disk.
         bool build(anka::Graphics::D3D12::OD3D12Context& context, const float sunDir[3]);
         void release(void);

         // The environment + irradiance cubemap SRVs (non-shader-visible) the skybox +
         // lighting passes copy into the frame descriptor ring. Null until built.
         D3D12_CPU_DESCRIPTOR_HANDLE environmentSrv(void) const;
         D3D12_CPU_DESCRIPTOR_HANDLE irradianceSrv(void) const;

      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_RENDERER_OIBLBAKER_HPP
