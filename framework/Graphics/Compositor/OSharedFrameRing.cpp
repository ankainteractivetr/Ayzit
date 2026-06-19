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


#include "pch.h"
#include "OSharedFrameRing.hpp"
#include "framework/Graphics/D3D12/D3D12Common.hpp"

#include <atomic>

using namespace anka::Graphics::Compositor;
using namespace anka::Graphics::D3D12;


// -----------------------------------------------------------------------------
// OSharedFrameRing::Impl Definition
// -----------------------------------------------------------------------------
struct OSharedFrameRing::Impl
{
   static constexpr DXGI_FORMAT k_format {DXGI_FORMAT_R8G8B8A8_UNORM};

   ID3D12Device*                        m_device {nullptr};
   winrt::com_ptr<ID3D12DescriptorHeap> m_rtvHeap;
   std::uint32_t                        m_rtvSize {0};
   winrt::com_ptr<ID3D12Resource>       m_targets[OSharedFrameRing::k_count];

   // Worker-only round-robin cursor; per-slot the producer's render-completion (produce)
   // fence value, the consumer's read-completion fence value, and a published-unconsumed
   // flag -- atomic so the GPU-fence-gated slot recycling stays correct; produce and the
   // compose pass now run on the same worker thread (the atomics also remain valid there).
   std::uint32_t              m_writeSlot {OSharedFrameRing::k_count - 1};
   std::atomic<std::uint64_t> m_produceValue[OSharedFrameRing::k_count] {};
   std::atomic<std::uint64_t> m_readValue[OSharedFrameRing::k_count] {};
   std::atomic<bool>          m_pending[OSharedFrameRing::k_count] {};

   void ensureRtvHeap(void)
   {
      if (m_rtvHeap)
         return;

      D3D12_DESCRIPTOR_HEAP_DESC desc {};
      desc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
      desc.NumDescriptors = OSharedFrameRing::k_count;
      desc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

      winrt::check_hresult(m_device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(m_rtvHeap.put())));
      m_rtvSize = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
   }

   D3D12_CPU_DESCRIPTOR_HANDLE handle(std::uint32_t slot) const
   {
      D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
      rtv.ptr += static_cast<SIZE_T>(slot) * m_rtvSize;

      return rtv;
   }

   D3D12_CLEAR_VALUE colorClear(void) const
   {
      D3D12_CLEAR_VALUE clear {};
      clear.Format   = k_format;
      clear.Color[3] = 1.0f;   // opaque black

      return clear;
   }

   winrt::com_ptr<ID3D12Resource> createTarget(std::uint32_t width, std::uint32_t height)
   {
      const D3D12_HEAP_PROPERTIES heap = heapProperties(D3D12_HEAP_TYPE_DEFAULT);
      D3D12_RESOURCE_DESC desc = texture2DDescription(k_format, width, height);
      desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

      const D3D12_CLEAR_VALUE clear = colorClear();
      winrt::com_ptr<ID3D12Resource> resource;
      winrt::check_hresult(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
         D3D12_RESOURCE_STATE_RENDER_TARGET, &clear, IID_PPV_ARGS(resource.put())));
      return resource;
   }

   void rebuild(ID3D12Device* device, std::uint32_t width, std::uint32_t height)
   {
      m_device = device;
      ensureRtvHeap();

      for (std::uint32_t i = 0; i < OSharedFrameRing::k_count; ++i) {
         m_targets[i] = createTarget(width, height);
         m_device->CreateRenderTargetView(m_targets[i].get(), nullptr, handle(i));
         m_produceValue[i].store(0);
         m_readValue[i].store(0);
         m_pending[i].store(false);
      }

      m_writeSlot = OSharedFrameRing::k_count - 1;
   }

   void release(void)
   {
      for (auto& target : m_targets)
         target = nullptr;

      m_rtvHeap = nullptr;
      m_rtvSize = 0;
      m_device  = nullptr;
   }

   // A slot is reusable iff it holds no unconsumed frame AND both its render (produce
   // fence) and its last read (read fence) have retired on the GPU. The read gate is
   // trivially met for a slot that was dropped rather than composed (its read value still
   // holds an earlier, long-passed value), so the produce gate alone protects those.
   bool slotReady(std::uint32_t slot, ID3D12Fence* produceFence, ID3D12Fence* readFence) const
   {
      return !m_pending[slot].load()
          && produceFence->GetCompletedValue() >= m_produceValue[slot].load()
          && readFence->GetCompletedValue() >= m_readValue[slot].load();
   }

   std::optional<std::uint32_t> acquireWriteSlot(ID3D12Fence* produceFence, ID3D12Fence* readFence)
   {
      for (std::uint32_t i = 0; i < OSharedFrameRing::k_count; ++i) {
         const std::uint32_t slot = (m_writeSlot + 1 + i) % OSharedFrameRing::k_count;
         if (slotReady(slot, produceFence, readFence)) {
            m_writeSlot = slot;
            return slot;
         }
      }

      return std::nullopt;
   }
};


// -----------------------------------------------------------------------------
// OSharedFrameRing Implementation
// -----------------------------------------------------------------------------
OSharedFrameRing::OSharedFrameRing() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OSharedFrameRing::~OSharedFrameRing() noexcept = default;
// -----------------------------------------------------------------------------
bool OSharedFrameRing::rebuild(ID3D12Device* device, std::uint32_t widthPx, std::uint32_t heightPx)
{
   if (device == nullptr || widthPx == 0 || heightPx == 0)
      return false;

   m_pImpl->rebuild(device, widthPx, heightPx);
   return true;
}
// -----------------------------------------------------------------------------
void OSharedFrameRing::release(void)
{
   m_pImpl->release();
}
// -----------------------------------------------------------------------------
std::uint32_t OSharedFrameRing::count(void) const
{
   return k_count;
}
// -----------------------------------------------------------------------------
ID3D12Resource* OSharedFrameRing::resource(std::uint32_t slot) const
{
   return slot < k_count ? m_pImpl->m_targets[slot].get() : nullptr;
}
// -----------------------------------------------------------------------------
D3D12_CPU_DESCRIPTOR_HANDLE OSharedFrameRing::rtv(std::uint32_t slot) const
{
   return m_pImpl->handle(slot);
}
// -----------------------------------------------------------------------------
std::optional<std::uint32_t> OSharedFrameRing::acquireWriteSlot(ID3D12Fence* produceFence, ID3D12Fence* readFence)
{
   if (produceFence == nullptr || readFence == nullptr)
      return std::nullopt;

   return m_pImpl->acquireWriteSlot(produceFence, readFence);
}
// -----------------------------------------------------------------------------
void OSharedFrameRing::markPublished(std::uint32_t slot, std::uint64_t produceFenceValue)
{
   if (slot >= k_count)
      return;

   m_pImpl->m_produceValue[slot].store(produceFenceValue);   // record the gate before exposing the slot
   m_pImpl->m_pending[slot].store(true);
}
// -----------------------------------------------------------------------------
void OSharedFrameRing::markSuperseded(std::uint32_t slot)
{
   if (slot < k_count)
      m_pImpl->m_pending[slot].store(false);   // dropped frame; produce fence still gates reuse
}
// -----------------------------------------------------------------------------
void OSharedFrameRing::markRead(std::uint32_t slot, std::uint64_t readFenceValue)
{
   if (slot >= k_count)
      return;

   m_pImpl->m_readValue[slot].store(readFenceValue);   // publish the value before clearing pending
   m_pImpl->m_pending[slot].store(false);
}
// -----------------------------------------------------------------------------
