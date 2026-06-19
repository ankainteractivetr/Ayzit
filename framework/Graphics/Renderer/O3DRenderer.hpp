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

#ifndef ANKA_GRAPHICS_RENDERER_O3DRENDERER_HPP
#define ANKA_GRAPHICS_RENDERER_O3DRENDERER_HPP

#include "I3DRenderer.hpp"

#include <cstdint>
#include <memory>

namespace anka::Graphics::Renderer
{
   // The Direct3D 12 implementation of the 3D renderer. It borrows the device and
   // presentation surface from the OD3D12Context (its keeper) and owns the drawing
   // state on top: one root signature + pipeline state built from build-compiled
   // HLSL (linear-blend skinning + Blinn-Phong over a base-color texture), the
   // uploaded mesh buffers and texture SRVs, and the per-frame constant buffers
   // (frame, per-object, and the bone palette re-posed every frame). It keeps the
   // model's skeleton and an animation sampler so each frame can pose it before
   // drawing. A singleton, like the framework's other renderers.
   class O3DRenderer final : public I3DRenderer
   {
      public:

         static O3DRenderer& getInstance();

         O3DRenderer(const O3DRenderer&) = delete;
         O3DRenderer(O3DRenderer&&) noexcept = delete;

         ~O3DRenderer() noexcept override;

         O3DRenderer& operator=(const O3DRenderer&) = delete;
         O3DRenderer& operator=(O3DRenderer&&) noexcept = delete;

         //
         // IObject overrides
         //

         const std::wstring& getName(void) const override;
         void                setName(const std::wstring& name) override;

         std::uint64_t getId(void) const override;

         //
         // IRenderer overrides
         //

         bool initialize(void) override;
         bool deinitialize(void) override;

         //
         // I3DRenderer overrides
         //

         bool resize(std::uint32_t widthPx, std::uint32_t heightPx) override;
         bool setModel(const Model::Model& model) override;
         void clearModel(void) override;
         void updateAnimation(int clipIndex, double timeSeconds) override;
         void recordScene(const RenderView& view, D3D12_CPU_DESCRIPTOR_HANDLE backBufferRtv) override;

      private:

         // Singleton COTOR
         O3DRenderer();

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_RENDERER_O3DRENDERER_HPP
