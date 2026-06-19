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
#include "ORenderTargetPool.hpp"
#include "ORenderTarget.hpp"
#include "D3D12Common.hpp"

#include <string>
#include <unordered_map>
#include <vector>

using namespace anka::Graphics::D3D12;


// -----------------------------------------------------------------------------
// ORenderTargetPool::Impl Definition
// -----------------------------------------------------------------------------
struct ORenderTargetPool::Impl
{
   // Headroom in the RTV + SRV source heaps for the offscreen targets the phases add
   // (G-buffer, HDR, SSAO, bloom) without resizing the heaps each time.
   static constexpr std::uint32_t k_maxTargets {16};

   // A declared target: its key and format, kept so rebuild() recreates the same set at
   // a new size. Ordered (not a map) so each target keeps a stable heap slot.
   struct Spec
   {
      std::wstring key;
      DXGI_FORMAT  format {DXGI_FORMAT_UNKNOWN};
   };

   ID3D12Device*                                   device {nullptr};
   winrt::com_ptr<ID3D12DescriptorHeap>            rtvHeap;
   winrt::com_ptr<ID3D12DescriptorHeap>            srvHeap;   // non-shader-visible source
   std::uint32_t                                   rtvSize {0};
   std::uint32_t                                   srvSize {0};
   std::vector<Spec>                               specs;
   std::unordered_map<std::wstring, ORenderTarget> targets;

   winrt::com_ptr<ID3D12DescriptorHeap> makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE type, D3D12_DESCRIPTOR_HEAP_FLAGS flags) const
   {
      D3D12_DESCRIPTOR_HEAP_DESC desc {};
      desc.Type           = type;
      desc.NumDescriptors = k_maxTargets;
      desc.Flags          = flags;

      winrt::com_ptr<ID3D12DescriptorHeap> heap;
      winrt::check_hresult(device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(heap.put())));
      return heap;
   }

   void ensureHeaps(void)
   {
      if (rtvHeap)
         return;

      rtvHeap = makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, D3D12_DESCRIPTOR_HEAP_FLAG_NONE);
      srvHeap = makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, D3D12_DESCRIPTOR_HEAP_FLAG_NONE);
      rtvSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
      srvSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
   }

   D3D12_CPU_DESCRIPTOR_HANDLE handleAt(ID3D12DescriptorHeap* heap, std::uint32_t size, std::uint32_t slot) const
   {
      D3D12_CPU_DESCRIPTOR_HANDLE handle = heap->GetCPUDescriptorHandleForHeapStart();
      handle.ptr += static_cast<SIZE_T>(slot) * size;

      return handle;
   }

   D3D12_CLEAR_VALUE colorClear(DXGI_FORMAT format) const
   {
      D3D12_CLEAR_VALUE clear {};
      clear.Format   = format;
      clear.Color[3] = 1.0f;   // opaque black -- matches the scene clear color

      return clear;
   }

   winrt::com_ptr<ID3D12Resource> createColorResource(DXGI_FORMAT format, std::uint32_t width, std::uint32_t height)
   {
      const D3D12_HEAP_PROPERTIES heap = heapProperties(D3D12_HEAP_TYPE_DEFAULT);
      D3D12_RESOURCE_DESC desc = texture2DDescription(format, width, height);
      desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

      const D3D12_CLEAR_VALUE clear = colorClear(format);
      winrt::com_ptr<ID3D12Resource> resource;
      winrt::check_hresult(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
         D3D12_RESOURCE_STATE_RENDER_TARGET, &clear, IID_PPV_ARGS(resource.put())));
      return resource;
   }

   D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc(DXGI_FORMAT format) const
   {
      D3D12_SHADER_RESOURCE_VIEW_DESC desc {};
      desc.Format                  = format;
      desc.ViewDimension           = D3D12_SRV_DIMENSION_TEXTURE2D;
      desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
      desc.Texture2D.MipLevels     = 1;

      return desc;
   }

   ORenderTarget makeColorTarget(DXGI_FORMAT format, std::uint32_t width, std::uint32_t height, std::uint32_t slot)
   {
      ORenderTarget target;
      target.format   = format;
      target.state    = D3D12_RESOURCE_STATE_RENDER_TARGET;
      target.resource = createColorResource(format, width, height);
      target.rtv      = handleAt(rtvHeap.get(), rtvSize, slot);
      target.srv      = handleAt(srvHeap.get(), srvSize, slot);

      device->CreateRenderTargetView(target.resource.get(), nullptr, target.rtv);
      const D3D12_SHADER_RESOURCE_VIEW_DESC srv = srvDesc(format);
      device->CreateShaderResourceView(target.resource.get(), &srv, target.srv);
      return target;
   }

   void declareColor(const wchar_t* key, DXGI_FORMAT format)
   {
      for (Spec& spec : specs)
         if (spec.key == key) {
            spec.format = format;
            return;
         }

      specs.push_back(Spec {key, format});
   }

   void rebuild(ID3D12Device* dev, std::uint32_t width, std::uint32_t height)
   {
      device = dev;
      ensureHeaps();

      targets.clear();
      for (std::uint32_t i = 0; i < specs.size(); ++i)
         targets[specs[i].key] = makeColorTarget(specs[i].format, width, height, i);
   }

   void release(void)
   {
      targets.clear();
      rtvHeap = nullptr;
      srvHeap = nullptr;
      rtvSize = 0;
      srvSize = 0;
      device  = nullptr;
   }

   ORenderTarget* find(const wchar_t* key)
   {
      const auto entry = targets.find(key);
      return entry == targets.end() ? nullptr : &entry->second;
   }

   void transitionTo(ID3D12GraphicsCommandList* cmd, const wchar_t* key, D3D12_RESOURCE_STATES newState)
   {
      ORenderTarget* target = find(key);
      if (!target || target->state == newState)
         return;

      const D3D12_RESOURCE_BARRIER barrier = transition(target->resource.get(), target->state, newState);
      cmd->ResourceBarrier(1, &barrier);
      target->state = newState;
   }
};


// -----------------------------------------------------------------------------
// ORenderTargetPool Implementation
// -----------------------------------------------------------------------------
ORenderTargetPool::ORenderTargetPool() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
ORenderTargetPool::~ORenderTargetPool() noexcept = default;
// -----------------------------------------------------------------------------
void ORenderTargetPool::declareColor(const wchar_t* key, DXGI_FORMAT format)
{
   m_pImpl->declareColor(key, format);
}
// -----------------------------------------------------------------------------
void ORenderTargetPool::rebuild(ID3D12Device* device, std::uint32_t widthPx, std::uint32_t heightPx)
{
   if (device == nullptr || widthPx == 0 || heightPx == 0)
      return;

   m_pImpl->rebuild(device, widthPx, heightPx);
}
// -----------------------------------------------------------------------------
void ORenderTargetPool::release(void)
{
   m_pImpl->release();
}
// -----------------------------------------------------------------------------
ORenderTarget* ORenderTargetPool::find(const wchar_t* key)
{
   return m_pImpl->find(key);
}
// -----------------------------------------------------------------------------
void ORenderTargetPool::transitionTo(ID3D12GraphicsCommandList* cmd, const wchar_t* key, D3D12_RESOURCE_STATES newState)
{
   m_pImpl->transitionTo(cmd, key, newState);
}
// -----------------------------------------------------------------------------
