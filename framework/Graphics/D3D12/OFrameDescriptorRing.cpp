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
#include "OFrameDescriptorRing.hpp"

#include <cassert>

using namespace anka::Graphics::D3D12;


// -----------------------------------------------------------------------------
// OFrameDescriptorRing::Impl Definition
// -----------------------------------------------------------------------------
struct OFrameDescriptorRing::Impl
{
   ID3D12Device*                        device {nullptr};
   winrt::com_ptr<ID3D12DescriptorHeap> heap;
   std::uint32_t                        increment {0};
   std::uint32_t                        perFrame {0};
   std::uint32_t                        frameBase {0};   // first slot of the active region
   std::uint32_t                        cursor {0};      // next free slot within the region

   void createHeap(std::uint32_t total)
   {
      D3D12_DESCRIPTOR_HEAP_DESC desc {};
      desc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
      desc.NumDescriptors = total;
      desc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;

      winrt::check_hresult(device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(heap.put())));
      increment = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
   }

   D3D12_CPU_DESCRIPTOR_HANDLE cpuAt(std::uint32_t slot) const
   {
      D3D12_CPU_DESCRIPTOR_HANDLE handle = heap->GetCPUDescriptorHandleForHeapStart();
      handle.ptr += static_cast<SIZE_T>(slot) * increment;

      return handle;
   }

   D3D12_GPU_DESCRIPTOR_HANDLE gpuAt(std::uint32_t slot) const
   {
      D3D12_GPU_DESCRIPTOR_HANDLE handle = heap->GetGPUDescriptorHandleForHeapStart();
      handle.ptr += static_cast<UINT64>(slot) * increment;

      return handle;
   }

   void beginFrame(ID3D12GraphicsCommandList* cmd, std::uint32_t frameIndex)
   {
      frameBase = frameIndex * perFrame;
      cursor    = 0;

      ID3D12DescriptorHeap* heaps[] = {heap.get()};
      cmd->SetDescriptorHeaps(1, heaps);
   }

   // Wrap the cursor if a frame somehow over-allocates: a stale table is far better than
   // running off the region. The renderer grows the region to the loaded model's worst
   // case (see O3DRenderer::setModel), so on a sized ring this never fires. The assert
   // guards the one case a wrap can't save: a single count bigger than the whole region.
   // Wrapping that would overwrite descriptors an earlier draw in this same not-yet-
   // executed command list still points at -- silent texture corruption, not a crash.
   std::uint32_t reserve(std::uint32_t count)
   {
      assert(count <= perFrame && "stage() count exceeds the per-frame region; grow the ring");

      if (cursor + count > perFrame)
         cursor = 0;

      const std::uint32_t at = frameBase + cursor;
      cursor += count;
      return at;
   }

   D3D12_GPU_DESCRIPTOR_HANDLE stage(const D3D12_CPU_DESCRIPTOR_HANDLE* sources, std::uint32_t count)
   {
      const std::uint32_t base = reserve(count);

      for (std::uint32_t i = 0; i < count; ++i)
         device->CopyDescriptorsSimple(1, cpuAt(base + i), sources[i], D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

      return gpuAt(base);
   }
};


// -----------------------------------------------------------------------------
// OFrameDescriptorRing Implementation
// -----------------------------------------------------------------------------
OFrameDescriptorRing::OFrameDescriptorRing() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OFrameDescriptorRing::~OFrameDescriptorRing() noexcept = default;
// -----------------------------------------------------------------------------
bool OFrameDescriptorRing::initialize(ID3D12Device* device, std::uint32_t perFrameCount, std::uint32_t frameCount)
{
   if (device == nullptr || perFrameCount == 0 || frameCount == 0)
      return false;

   release();
   m_pImpl->device   = device;
   m_pImpl->perFrame = perFrameCount;

   try {
      m_pImpl->createHeap(perFrameCount * frameCount);
   } catch (const winrt::hresult_error&) {
      release();
      return false;
   }
   return true;
}
// -----------------------------------------------------------------------------
void OFrameDescriptorRing::release(void)
{
   m_pImpl->heap      = nullptr;
   m_pImpl->device    = nullptr;
   m_pImpl->increment = 0;
   m_pImpl->perFrame  = 0;
   m_pImpl->frameBase = 0;
   m_pImpl->cursor    = 0;
}
// -----------------------------------------------------------------------------
std::uint32_t OFrameDescriptorRing::perFrameCapacity(void) const
{
   return m_pImpl->perFrame;
}
// -----------------------------------------------------------------------------
void OFrameDescriptorRing::beginFrame(ID3D12GraphicsCommandList* cmd, std::uint32_t frameIndex)
{
   m_pImpl->beginFrame(cmd, frameIndex);
}
// -----------------------------------------------------------------------------
D3D12_GPU_DESCRIPTOR_HANDLE OFrameDescriptorRing::stage(const D3D12_CPU_DESCRIPTOR_HANDLE* sources, std::uint32_t count)
{
   return m_pImpl->stage(sources, count);
}
// -----------------------------------------------------------------------------
