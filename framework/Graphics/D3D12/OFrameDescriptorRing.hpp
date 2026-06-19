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

#ifndef ANKA_GRAPHICS_D3D12_OFRAMEDESCRIPTORRING_HPP
#define ANKA_GRAPHICS_D3D12_OFRAMEDESCRIPTORRING_HPP

#include <d3d12.h>

#include <cstdint>
#include <memory>

namespace anka::Graphics::D3D12
{
   // The one shader-visible CBV/SRV/UAV descriptor heap the frame binds, a linear
   // allocator carved into one region per frame-in-flight (the standard "ring" pattern,
   // RTR4 §3 / D3D12 samples). Only one such heap may be bound at a time, so every pass
   // funnels its descriptor tables through this: each frame the region's cursor resets,
   // passes stage() the descriptors a table needs (copied in from non-shader-visible
   // source heaps the targets/textures own) and get back a GPU handle to bind. The
   // single render worker is the only caller, so no locking is needed. Owned by the
   // renderer and handed to passes through OPassContext.
   class OFrameDescriptorRing
   {
      public:

         OFrameDescriptorRing();
         ~OFrameDescriptorRing() noexcept;

         OFrameDescriptorRing(const OFrameDescriptorRing&) = delete;
         OFrameDescriptorRing& operator=(const OFrameDescriptorRing&) = delete;

         // Create the heap: 'frameCount' regions of 'perFrameCount' descriptors each.
         // Re-initializing releases the prior heap first. False on failure.
         bool initialize(ID3D12Device* device, std::uint32_t perFrameCount, std::uint32_t frameCount);
         void release(void);

         // The descriptors a single frame's region holds. The renderer grows the ring when
         // a freshly loaded model would stage more than this, so reserve() never wraps.
         std::uint32_t perFrameCapacity(void) const;

         // Begin frame 'frameIndex': reset that region's cursor and bind the heap on
         // 'cmd' as the frame's sole CBV/SRV/UAV heap. Call once before any pass records.
         void beginFrame(ID3D12GraphicsCommandList* cmd, std::uint32_t frameIndex);

         // Copy 'count' source CPU descriptors (any non-shader-visible CBV/SRV/UAV
         // handles, not necessarily contiguous) into consecutive slots of the current
         // region and return the GPU handle of the first -- a table base to bind.
         D3D12_GPU_DESCRIPTOR_HANDLE stage(const D3D12_CPU_DESCRIPTOR_HANDLE* sources, std::uint32_t count);

      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_D3D12_OFRAMEDESCRIPTORRING_HPP
