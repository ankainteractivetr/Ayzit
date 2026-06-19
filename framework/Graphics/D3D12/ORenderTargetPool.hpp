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

#ifndef ANKA_GRAPHICS_D3D12_ORENDERTARGETPOOL_HPP
#define ANKA_GRAPHICS_D3D12_ORENDERTARGETPOOL_HPP

#include <d3d12.h>

#include <cstdint>
#include <memory>

namespace anka::Graphics::D3D12
{
   struct ORenderTarget;

   // Owns the renderer's offscreen render targets (the G-buffer, HDR scene, SSAO and
   // bloom targets) plus their render-target views (a private RTV heap) and a non-shader-
   // visible SRV per target (a private source heap the frame descriptor ring copies from).
   // Targets are declared once by name + format (declareColor) and the pool (re)creates
   // every declared target at the current size on rebuild() -- so adding a target is one
   // declareColor() call, not a pool change (open/closed). The renderer drives its
   // lifetime: declare once, rebuild() at (re)size, release() on teardown -- so the
   // targets track the window for free. transitionTo() records a resource barrier only
   // when the cached state changes, the hand-tracked, no-solver approach a fixed pass
   // order makes correct.
   class ORenderTargetPool
   {
      public:

         ORenderTargetPool();
         ~ORenderTargetPool() noexcept;

         ORenderTargetPool(const ORenderTargetPool&) = delete;
         ORenderTargetPool& operator=(const ORenderTargetPool&) = delete;

         // Register a window-sized color target. Declarations persist across rebuilds;
         // re-declaring a key just updates its format. Call before the first rebuild().
         void declareColor(const wchar_t* key, DXGI_FORMAT format);

         // (Re)create every declared target at this pixel size, replacing any existing
         // ones (call after a GPU drain). A zero dimension is ignored.
         void rebuild(ID3D12Device* device, std::uint32_t widthPx, std::uint32_t heightPx);

         // Drop all target resources + the descriptor heaps (before the device dies).
         // Declarations are kept so a later rebuild() recreates the same set.
         void release(void);

         // The target registered under 'key', or null. Non-owning.
         ORenderTarget* find(const wchar_t* key);

         // Barrier 'key' into 'newState' iff it is not already there, updating the
         // cached state. A no-op for an unknown key.
         void transitionTo(ID3D12GraphicsCommandList* cmd, const wchar_t* key, D3D12_RESOURCE_STATES newState);

      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_D3D12_ORENDERTARGETPOOL_HPP
