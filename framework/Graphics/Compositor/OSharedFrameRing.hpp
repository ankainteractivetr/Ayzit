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

#ifndef ANKA_GRAPHICS_COMPOSITOR_OSHAREDFRAMERING_HPP
#define ANKA_GRAPHICS_COMPOSITOR_OSHAREDFRAMERING_HPP

#include <d3d12.h>

#include <cstdint>
#include <memory>
#include <optional>

namespace anka::Graphics::Compositor
{
   // A ring of N offscreen scene-color targets the render worker rotates through and
   // the compositor reads, so the two run at independent rates without one stalling
   // the other (triple buffering). Each target is an R8G8B8A8 render target the worker
   // draws into; the compositor wraps it through D3D11On12 and samples it.
   //
   // Producer/consumer safety with a single GPU queue: a slot is reusable only when it
   // is (1) not "published-unconsumed" (a frame the consumer may still take) AND (2) its
   // own GPU writes are retired -- the producer's render of it (produce fence) and, if it
   // was composed, the consumer's read of it (read fence). (1) is a per-slot atomic flag
   // the producer sets on publish; it is cleared either when the consumer marks the slot
   // read OR when a newer frame supersedes it unclaimed (markSuperseded) -- a dropped
   // frame is never read, so without that path its flag would leak and the ring would
   // collapse to single-buffering. (2) is two per-slot atomic fence values the producer
   // polls. Together they cap the producer at N-1 frames ahead and never overwrite a slot
   // mid-render or mid-read. Owns the targets + their RTVs (its own descriptor heap).
   class OSharedFrameRing
   {
      public:

         // Triple-buffered: one slot being read, one in flight, one free to write.
         static constexpr std::uint32_t k_count {3};

         OSharedFrameRing();
         ~OSharedFrameRing() noexcept;

         OSharedFrameRing(const OSharedFrameRing&) = delete;
         OSharedFrameRing& operator=(const OSharedFrameRing&) = delete;

         // (Re)create all slots at this pixel size (call after a GPU drain, while the
         // worker is parked). A zero dimension is ignored.
         bool rebuild(ID3D12Device* device, std::uint32_t widthPx, std::uint32_t heightPx);
         void release(void);

         std::uint32_t               count(void) const;
         ID3D12Resource*             resource(std::uint32_t slot) const;
         D3D12_CPU_DESCRIPTOR_HANDLE rtv(std::uint32_t slot) const;

         // Producer (worker): the next slot to render into -- round-robin to one whose
         // render and read are both retired on the GPU and which holds no unconsumed
         // frame. nullopt if all N are busy (the worker waits briefly and retries).
         // Advances the cursor.
         std::optional<std::uint32_t> acquireWriteSlot(ID3D12Fence* produceFence, ID3D12Fence* readFence);

         // Producer: the just-rendered slot now holds a frame the consumer may take; it is
         // not reusable until its render (produceFenceValue) retires AND it is either read
         // or superseded. Records the produce value before exposing the slot.
         void markPublished(std::uint32_t slot, std::uint64_t produceFenceValue);

         // Producer: a newer frame replaced this slot's frame in the mailbox before the
         // consumer took it (a dropped frame). Clear the unconsumed flag; reuse is still
         // gated by the produce fence so the GPU finishes writing it first.
         void markSuperseded(std::uint32_t slot);

         // Consumer (compositor): the fence value at which its read of 'slot' completes,
         // which (with the produce fence) frees the slot for the producer to reuse.
         void markRead(std::uint32_t slot, std::uint64_t readFenceValue);

      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_COMPOSITOR_OSHAREDFRAMERING_HPP
