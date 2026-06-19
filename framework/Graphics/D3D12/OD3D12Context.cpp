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
#include "OD3D12Context.hpp"
#include "D3D12Common.hpp"
#include "framework/Core/Object/ObjectIdentity.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <mutex>

using namespace anka::Graphics::D3D12;
using namespace anka::Core::Object;


// -----------------------------------------------------------------------------
// OD3D12Context::Impl Definition
// -----------------------------------------------------------------------------
struct OD3D12Context::Impl
{
   static constexpr DXGI_FORMAT k_backBufferFormat {DXGI_FORMAT_R8G8B8A8_UNORM};
   static constexpr DXGI_FORMAT k_textureFormat    {DXGI_FORMAT_B8G8R8A8_UNORM};

   // The depth buffer is sampled by the deferred passes (SSAO, lighting), so it is a
   // typeless resource read through two typed views: D32_FLOAT as a depth target, and
   // R32_FLOAT as a shader resource. depthFormat() (the DSV / PSO format) stays D32_FLOAT.
   static constexpr DXGI_FORMAT k_depthResourceFormat {DXGI_FORMAT_R32_TYPELESS};
   static constexpr DXGI_FORMAT k_depthFormat         {DXGI_FORMAT_D32_FLOAT};
   static constexpr DXGI_FORMAT k_depthSrvFormat      {DXGI_FORMAT_R32_FLOAT};

   ObjectIdentity m_identity {L"Direct3D12ContextObject"};
   bool           m_initialized {false};
   bool           m_uploading {false};

   std::uint32_t m_width {0};
   std::uint32_t m_height {0};
   std::uint32_t m_currentSlot {0};   // the ring slot the worker is recording into this frame

   winrt::com_ptr<ID3D12Device>       m_device;
   winrt::com_ptr<ID3D12CommandQueue> m_queue;
   winrt::com_ptr<IDXGIFactory4>      m_factory;

   winrt::com_ptr<ID3D12DescriptorHeap> m_dsvHeap;
   winrt::com_ptr<ID3D12DescriptorHeap> m_depthSrvHeap;   // non-shader-visible, 1 SRV onto m_depth
   winrt::com_ptr<ID3D12Resource>       m_depth;

   // The presentation swap chain + scene-target ring live in the Direct2D compositor;
   // this context renders into a ring slot (bound by RTV) and signals -- it never
   // presents. One command allocator per ring slot: the worker resets allocator[slot]
   // only after the slot's prior frame was read (ring back-pressure), so in-flight
   // commands are never trampled. One command list is fine -- a single worker thread.
   winrt::com_ptr<ID3D12CommandAllocator>    m_allocators[OD3D12Context::k_frameCount];
   winrt::com_ptr<ID3D12GraphicsCommandList> m_commandList;

   winrt::com_ptr<ID3D12CommandAllocator>      m_uploadAllocator;
   winrt::com_ptr<ID3D12GraphicsCommandList>   m_uploadList;
   std::vector<winrt::com_ptr<ID3D12Resource>> m_uploadTemps;

   // The produce fence + value (the worker's per-frame Signal; carried in the ticket).
   // m_fenceValue is atomic and mutated ONLY under m_queueLock -- the single mutex that
   // serializes every queue submission shared by the worker (scene) and the UI-thread
   // compositor (compose). m_fenceEvent is for waitForGpu drains (worker parked then).
   winrt::com_ptr<ID3D12Fence> m_fence;
   winrt::handle               m_fenceEvent;
   std::atomic<std::uint64_t>  m_fenceValue {0};
   std::mutex                  m_queueLock;

   // The CPU-tracked state of the shared depth buffer (a new resource starts in
   // DEPTH_WRITE). transitionDepth() barriers only on a real change.
   D3D12_RESOURCE_STATES m_depthState {D3D12_RESOURCE_STATE_DEPTH_WRITE};

   //
   // IObject delegation
   //

   const std::wstring& getObjectName(void) const
   {
      return m_identity.name();
   }

   void setObjectName(const std::wstring& name)
   {
      m_identity.setName(name);
   }

   std::uint64_t getObjectId(void) const
   {
      return m_identity.id();
   }

   //
   // Device + adapter selection
   //

   std::uint32_t factoryFlags(void) const
   {
#if defined(_DEBUG)
      return DXGI_CREATE_FACTORY_DEBUG;
#else
      return 0;
#endif
   }

   void enableDebugLayer(void) const
   {
#if defined(_DEBUG)
      winrt::com_ptr<ID3D12Debug> debug;
      if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(debug.put()))))
         debug->EnableDebugLayer();
#endif
   }

   bool createDevice(void)
   {
      enableDebugLayer();
      winrt::check_hresult(CreateDXGIFactory2(factoryFlags(), IID_PPV_ARGS(m_factory.put())));

      return createHardwareDevice() || createWarpDevice();
   }

   // First non-software adapter that brings up a feature-level-11 device wins.
   bool createHardwareDevice(void)
   {
      winrt::com_ptr<IDXGIAdapter1> adapter;
      for (UINT i = 0; m_factory->EnumAdapters1(i, adapter.put()) != DXGI_ERROR_NOT_FOUND; ++i, adapter = nullptr) {
         DXGI_ADAPTER_DESC1 desc {};
         adapter->GetDesc1(&desc);

         if (!(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) &&
             SUCCEEDED(D3D12CreateDevice(adapter.get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(m_device.put()))))
            return true;
      }
      return false;
   }

   // WARP — the software rasterizer — keeps the viewport alive on a machine with
   // no Direct3D 12 hardware (a VM, a bare server) rather than failing outright.
   bool createWarpDevice(void)
   {
      winrt::com_ptr<IDXGIAdapter> warp;
      if (FAILED(m_factory->EnumWarpAdapter(IID_PPV_ARGS(warp.put()))))
         return false;

      return SUCCEEDED(D3D12CreateDevice(warp.get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(m_device.put())));
   }

   void createQueue(void)
   {
      D3D12_COMMAND_QUEUE_DESC desc {};
      desc.Type  = D3D12_COMMAND_LIST_TYPE_DIRECT;
      desc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;

      winrt::check_hresult(m_device->CreateCommandQueue(&desc, IID_PPV_ARGS(m_queue.put())));
   }

   //
   // Descriptor heaps + render targets
   //

   winrt::com_ptr<ID3D12DescriptorHeap> makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE type, std::uint32_t count) const
   {
      D3D12_DESCRIPTOR_HEAP_DESC desc {};
      desc.Type           = type;
      desc.NumDescriptors = count;
      desc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

      winrt::com_ptr<ID3D12DescriptorHeap> heap;
      winrt::check_hresult(m_device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(heap.put())));
      return heap;
   }

   void createDescriptorHeaps(void)
   {
      m_dsvHeap      = makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1);
      m_depthSrvHeap = makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 1);
   }

   D3D12_CLEAR_VALUE depthClearValue(void) const
   {
      D3D12_CLEAR_VALUE value {};
      value.Format             = k_depthFormat;
      value.DepthStencil.Depth = 1.0f;

      return value;
   }

   // A typeless resource cannot infer its DSV format, so the view is described explicitly
   // (D32_FLOAT over the R32_TYPELESS resource); the matching R32_FLOAT SRV is created by
   // the passes that sample it, off depth().
   D3D12_DEPTH_STENCIL_VIEW_DESC depthDsvDesc(void) const
   {
      D3D12_DEPTH_STENCIL_VIEW_DESC desc {};
      desc.Format        = k_depthFormat;
      desc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;

      return desc;
   }

   D3D12_SHADER_RESOURCE_VIEW_DESC depthSrvDesc(void) const
   {
      D3D12_SHADER_RESOURCE_VIEW_DESC desc {};
      desc.Format                  = k_depthSrvFormat;
      desc.ViewDimension           = D3D12_SRV_DIMENSION_TEXTURE2D;
      desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
      desc.Texture2D.MipLevels     = 1;

      return desc;
   }

   void createDepthBuffer(std::uint32_t width, std::uint32_t height)
   {
      const D3D12_HEAP_PROPERTIES heap = heapProperties(D3D12_HEAP_TYPE_DEFAULT);
      D3D12_RESOURCE_DESC desc = texture2DDescription(k_depthResourceFormat, width, height);
      desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

      const D3D12_CLEAR_VALUE clear = depthClearValue();
      winrt::check_hresult(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
         D3D12_RESOURCE_STATE_DEPTH_WRITE, &clear, IID_PPV_ARGS(m_depth.put())));
      m_depthState = D3D12_RESOURCE_STATE_DEPTH_WRITE;

      createDepthViews();
   }

   void transitionDepth(ID3D12GraphicsCommandList* cmd, D3D12_RESOURCE_STATES newState)
   {
      if (m_depthState == newState)
         return;

      const D3D12_RESOURCE_BARRIER value = transition(m_depth.get(), m_depthState, newState);
      cmd->ResourceBarrier(1, &value);
      m_depthState = newState;
   }

   void createDepthViews(void)
   {
      const D3D12_DEPTH_STENCIL_VIEW_DESC dsv = depthDsvDesc();
      m_device->CreateDepthStencilView(m_depth.get(), &dsv, m_dsvHeap->GetCPUDescriptorHandleForHeapStart());

      const D3D12_SHADER_RESOURCE_VIEW_DESC srv = depthSrvDesc();
      m_device->CreateShaderResourceView(m_depth.get(), &srv, m_depthSrvHeap->GetCPUDescriptorHandleForHeapStart());
   }

   void createTargets(std::uint32_t width, std::uint32_t height)
   {
      m_width  = width;
      m_height = height;

      createDepthBuffer(width, height);
   }

   void releaseTargets(void)
   {
      m_depth = nullptr;
   }

   //
   // Command objects + fence
   //

   void createCommandObjects(void)
   {
      for (auto& allocator : m_allocators)
         winrt::check_hresult(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(allocator.put())));

      winrt::check_hresult(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT,
         m_allocators[0].get(), nullptr, IID_PPV_ARGS(m_commandList.put())));
      winrt::check_hresult(m_commandList->Close());
   }

   void createUploadObjects(void)
   {
      winrt::check_hresult(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(m_uploadAllocator.put())));
      winrt::check_hresult(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT,
         m_uploadAllocator.get(), nullptr, IID_PPV_ARGS(m_uploadList.put())));
      winrt::check_hresult(m_uploadList->Close());
   }

   void createSyncObjects(void)
   {
      winrt::check_hresult(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(m_fence.put())));
      m_fenceValue = 0;

      m_fenceEvent = winrt::handle {CreateEventW(nullptr, FALSE, FALSE, nullptr)};
      winrt::check_bool(static_cast<bool>(m_fenceEvent));
   }

   //
   // Bring-up / tear-down
   //

   void bringUp(std::uint32_t width, std::uint32_t height)
   {
      if (!createDevice())
         throw winrt::hresult_error {E_FAIL};

      createQueue();
      createDescriptorHeaps();
      createTargets(width, height);
      createCommandObjects();
      createUploadObjects();
      createSyncObjects();
      m_currentSlot = 0;
   }

   void resetAllocators(void)
   {
      for (auto& allocator : m_allocators)
         allocator = nullptr;

      m_uploadAllocator = nullptr;
   }

   void tearDown(void)
   {
      releaseTargets();
      m_dsvHeap = nullptr;
      m_depthSrvHeap = nullptr;
      m_commandList = nullptr;
      m_uploadList = nullptr;
      m_uploading = false;   // a device-loss mid-upload drops the session with the list it was recording
      resetAllocators();

      m_fence = nullptr;
      m_queue = nullptr;
      m_factory = nullptr;
      m_device = nullptr;
   }

   bool initialize(std::uint32_t width, std::uint32_t height)
   {
      if (m_initialized)
         return true;
      if (width == 0 || height == 0)
         return false;

      try {
         bringUp(width, height);
      } catch (const winrt::hresult_error&) {
         tearDown();
         return false;
      }
      m_initialized = true;
      return true;
   }

   bool deinitialize(void)
   {
      if (!m_initialized)
         return true;

      waitForGpu();
      tearDown();
      m_initialized = false;
      return true;
   }

   void reshape(std::uint32_t width, std::uint32_t height)
   {
      waitForGpu();
      releaseTargets();

      createTargets(width, height);
      m_currentSlot = 0;
   }

   bool resize(std::uint32_t width, std::uint32_t height)
   {
      if (!m_initialized || width == 0 || height == 0)
         return false;

      try {
         reshape(width, height);
      } catch (const winrt::hresult_error&) {
         return false;
      }
      return true;
   }

   //
   // Fence helpers
   //

   // Block (CPU) until the produce fence reaches 'target'. A removed device can never
   // signal, so a failed SetEventOnCompletion is treated as "nothing to wait on" rather
   // than thrown -- teardown after device loss must not crash. Lock-free: the single
   // fence event has at most one waiter (the worker's upload/clear, or a parked-worker
   // drain), never two at once.
   void waitFenceCpu(std::uint64_t target)
   {
      if (m_fence->GetCompletedValue() >= target)
         return;
      if (FAILED(m_fence->SetEventOnCompletion(target, m_fenceEvent.get())))
         return;

      WaitForSingleObject(m_fenceEvent.get(), INFINITE);
   }

   // Signal a fresh produce value under m_queueLock (serializing against the worker's
   // produce + the compositor's compose, which share the queue). A removed device cannot
   // accept the Signal -- swallow it so teardown after device loss stays crash-free.
   std::uint64_t signalDrainValue(void)
   {
      const std::lock_guard<std::mutex> lock {m_queueLock};

      const std::uint64_t target = ++m_fenceValue;
      return SUCCEEDED(m_queue->Signal(m_fence.get(), target)) ? target : 0;
   }

   // A full GPU drain. Called from the worker (model upload/clear) and, while the worker
   // is parked/joined, from resize/teardown -- the Signal is serialized by m_queueLock so
   // it never races a worker or compositor submit.
   void waitForGpu(void)
   {
      if (!m_queue || !m_fence)
         return;

      if (const std::uint64_t target = signalDrainValue())
         waitFenceCpu(target);
   }

   //
   // Frame boundary
   //

   void setViewport(void)
   {
      const D3D12_VIEWPORT viewport {0.0f, 0.0f, static_cast<float>(m_width), static_cast<float>(m_height), 0.0f, 1.0f};
      const D3D12_RECT     scissor {0, 0, static_cast<LONG>(m_width), static_cast<LONG>(m_height)};

      m_commandList->RSSetViewports(1, &viewport);
      m_commandList->RSSetScissorRects(1, &scissor);
   }

   // Open the frame's command list against the ring slot's allocator. The worker has
   // already ensured (via ring back-pressure) that this slot's prior GPU work is done,
   // so resetting allocator[slot] is safe. Records the slot for per-slot constants.
   void beginFrameForSlot(std::uint32_t slot)
   {
      m_currentSlot = slot;

      winrt::check_hresult(m_allocators[slot]->Reset());
      winrt::check_hresult(m_commandList->Reset(m_allocators[slot].get(), nullptr));
   }

   // Bind an offscreen render target (a ring slot, passed by RTV) + the depth buffer,
   // clear both, and set the full-surface viewport. One depth buffer is shared by all
   // ring slots: even when the producer runs N-1 frames ahead, every frame's commands
   // execute in submission order on the single queue, so frame K's depth use fully
   // retires before frame K+1's clear -- the slots never touch it concurrently.
   void beginSceneInto(D3D12_CPU_DESCRIPTOR_HANDLE rtv, const float clearColor[4])
   {
      const D3D12_CPU_DESCRIPTOR_HANDLE dsv = m_dsvHeap->GetCPUDescriptorHandleForHeapStart();
      m_commandList->OMSetRenderTargets(1, &rtv, FALSE, &dsv);

      m_commandList->ClearRenderTargetView(rtv, clearColor, 0, nullptr);
      m_commandList->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
      setViewport();
   }

   void executeCommandList(void)
   {
      ID3D12CommandList* lists[] = {m_commandList.get()};
      m_queue->ExecuteCommandLists(1, lists);
   }

   // Close + submit the scene command list and signal the produce fence; returns the
   // produce value (carried in the frame ticket). NO present. The CALLER holds
   // m_queueLock so the submit + Signal are serialized against the compositor's submit.
   std::uint64_t closeExecuteAndSignalProduce(void)
   {
      winrt::check_hresult(m_commandList->Close());
      executeCommandList();

      const std::uint64_t value = ++m_fenceValue;
      winrt::check_hresult(m_queue->Signal(m_fence.get(), value));
      return value;
   }

   //
   // Upload session
   //

   winrt::com_ptr<ID3D12Resource> makeBuffer(D3D12_HEAP_TYPE heapType, std::uint64_t bytes, D3D12_RESOURCE_STATES initialState)
   {
      const D3D12_HEAP_PROPERTIES heap = heapProperties(heapType);
      const D3D12_RESOURCE_DESC   desc = bufferDescription(bytes);

      winrt::com_ptr<ID3D12Resource> resource;
      winrt::check_hresult(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
         initialState, nullptr, IID_PPV_ARGS(resource.put())));
      return resource;
   }

   void writeUploadBuffer(ID3D12Resource* resource, const void* data, std::uint64_t bytes) const
   {
      void* mapped = nullptr;
      const D3D12_RANGE noRead {0, 0};
      winrt::check_hresult(resource->Map(0, &noRead, &mapped));

      std::memcpy(mapped, data, static_cast<std::size_t>(bytes));
      resource->Unmap(0, nullptr);
   }

   // Recover a leaked session before starting a fresh one. If a prior upload threw
   // between beginUpload and endUpload (e.g. CreateCommittedResource ran out of GPU
   // memory on a huge model), m_uploading was left true and its command list left
   // open. Close that list so it can be reset and drop the half-staged temps, so one
   // failed upload never wedges every later upload for the rest of the session.
   void recoverLeakedUpload(void)
   {
      if (!m_uploading)
         return;

      static_cast<void>(m_uploadList->Close());   // best-effort: return the open list to the closed state
      m_uploadTemps.clear();
      m_uploading = false;
   }

   bool beginUpload(void)
   {
      if (!m_initialized)
         return false;

      recoverLeakedUpload();
      winrt::check_hresult(m_uploadAllocator->Reset());
      winrt::check_hresult(m_uploadList->Reset(m_uploadAllocator.get(), nullptr));
      m_uploadTemps.clear();
      m_uploading = true;
      return true;
   }

   winrt::com_ptr<ID3D12Resource> createBuffer(const void* data, std::uint64_t bytes, D3D12_RESOURCE_STATES finalState)
   {
      if (!m_uploading || data == nullptr || bytes == 0)
         return nullptr;

      auto gpu     = makeBuffer(D3D12_HEAP_TYPE_DEFAULT, bytes, D3D12_RESOURCE_STATE_COPY_DEST);
      auto staging = makeBuffer(D3D12_HEAP_TYPE_UPLOAD, bytes, D3D12_RESOURCE_STATE_GENERIC_READ);
      writeUploadBuffer(staging.get(), data, bytes);

      m_uploadList->CopyResource(gpu.get(), staging.get());
      barrier(gpu.get(), D3D12_RESOURCE_STATE_COPY_DEST, finalState);
      m_uploadTemps.push_back(staging);
      return gpu;
   }

   void barrier(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after)
   {
      const D3D12_RESOURCE_BARRIER value = transition(resource, before, after);
      m_uploadList->ResourceBarrier(1, &value);
   }

   winrt::com_ptr<ID3D12Resource> makeDefaultTexture(std::uint32_t width, std::uint32_t height)
   {
      const D3D12_HEAP_PROPERTIES heap = heapProperties(D3D12_HEAP_TYPE_DEFAULT);
      const D3D12_RESOURCE_DESC   desc = texture2DDescription(k_textureFormat, width, height);

      winrt::com_ptr<ID3D12Resource> resource;
      winrt::check_hresult(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
         D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(resource.put())));
      return resource;
   }

   void copyRows(std::byte* dst, std::uint32_t dstPitch, const void* src, std::uint32_t srcPitch, std::uint32_t rows) const
   {
      const auto* source = static_cast<const std::byte*>(src);
      const std::uint32_t bytes = (std::min)(dstPitch, srcPitch);

      for (std::uint32_t row = 0; row < rows; ++row)
         std::memcpy(dst + static_cast<std::size_t>(row) * dstPitch, source + static_cast<std::size_t>(row) * srcPitch, bytes);
   }

   void fillTextureUpload(ID3D12Resource* staging, const D3D12_PLACED_SUBRESOURCE_FOOTPRINT& footprint,
                          const void* bgra, std::uint32_t height, std::uint32_t srcStride) const
   {
      std::byte* mapped = nullptr;
      const D3D12_RANGE noRead {0, 0};
      winrt::check_hresult(staging->Map(0, &noRead, reinterpret_cast<void**>(&mapped)));

      copyRows(mapped + footprint.Offset, footprint.Footprint.RowPitch, bgra, srcStride, height);
      staging->Unmap(0, nullptr);
   }

   void recordTextureCopy(ID3D12Resource* texture, ID3D12Resource* staging,
                          const D3D12_PLACED_SUBRESOURCE_FOOTPRINT& footprint, std::uint32_t subresource)
   {
      D3D12_TEXTURE_COPY_LOCATION source {};
      source.pResource       = staging;
      source.Type            = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
      source.PlacedFootprint = footprint;

      D3D12_TEXTURE_COPY_LOCATION dest {};
      dest.pResource        = texture;
      dest.Type             = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
      dest.SubresourceIndex = subresource;
      m_uploadList->CopyTextureRegion(&dest, 0, 0, 0, &source, nullptr);
   }

   // Stage 'bgra' rows and record a copy into one subresource of 'texture' (no barrier --
   // the caller owns the resource's state). The footprint is queried for that subresource
   // so a single-mip cube face (subresource = face) lands at staging offset 0.
   void copyPixelsInto(ID3D12Resource* texture, std::uint32_t subresource, const void* bgra, std::uint32_t height, std::uint32_t srcStride)
   {
      const D3D12_RESOURCE_DESC desc = texture->GetDesc();

      D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint {};
      std::uint64_t totalBytes {0};
      m_device->GetCopyableFootprints(&desc, subresource, 1, 0, &footprint, nullptr, nullptr, &totalBytes);

      auto staging = makeBuffer(D3D12_HEAP_TYPE_UPLOAD, totalBytes, D3D12_RESOURCE_STATE_GENERIC_READ);
      fillTextureUpload(staging.get(), footprint, bgra, height, srcStride);
      recordTextureCopy(texture, staging.get(), footprint, subresource);
      m_uploadTemps.push_back(staging);
   }

   winrt::com_ptr<ID3D12Resource> createTexture(const void* bgra, std::uint32_t width, std::uint32_t height, std::uint32_t srcStride)
   {
      if (!m_uploading || bgra == nullptr || width == 0 || height == 0)
         return nullptr;

      auto gpu = makeDefaultTexture(width, height);
      copyPixelsInto(gpu.get(), 0, bgra, height, srcStride);
      barrier(gpu.get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

      return gpu;
   }

   bool uploadIntoSubresource(ID3D12Resource* dst, std::uint32_t subresource, const void* bgra, std::uint32_t height, std::uint32_t srcStride)
   {
      if (!m_uploading || dst == nullptr || bgra == nullptr)
         return false;

      copyPixelsInto(dst, subresource, bgra, height, srcStride);
      return true;
   }

   void barrierUpload(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after)
   {
      barrier(resource, before, after);
   }

   // Submit the upload list + signal, holding m_queueLock so the ExecuteCommandLists
   // serializes against the compositor's D3D11On12 compose span on the shared queue (the
   // worker runs this off the UI thread, so the queue would otherwise race). Returns the
   // produce value the drain waits on.
   std::uint64_t submitUpload(void)
   {
      const std::lock_guard<std::mutex> lock {m_queueLock};

      winrt::check_hresult(m_uploadList->Close());
      ID3D12CommandList* lists[] = {m_uploadList.get()};
      m_queue->ExecuteCommandLists(1, lists);

      const std::uint64_t target = ++m_fenceValue;
      winrt::check_hresult(m_queue->Signal(m_fence.get(), target));
      return target;
   }

   bool endUpload(void)
   {
      if (!m_uploading)
         return false;

      waitFenceCpu(submitUpload());   // drain (CPU wait outside the lock) before reusing staging
      m_uploadTemps.clear();
      m_uploading = false;
      return true;
   }
};

// -----------------------------------------------------------------------------
// OD3D12Context Implementation
// -----------------------------------------------------------------------------
OD3D12Context::OD3D12Context() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OD3D12Context::~OD3D12Context() noexcept
{
   m_pImpl->deinitialize();
}
// -----------------------------------------------------------------------------
OD3D12Context& OD3D12Context::getInstance()
{
   static OD3D12Context s_instance;
   return s_instance;
}
// -----------------------------------------------------------------------------
const std::wstring& OD3D12Context::getName(void) const
{
   return m_pImpl->getObjectName();
}
// -----------------------------------------------------------------------------
void OD3D12Context::setName(const std::wstring& name)
{
   m_pImpl->setObjectName(name);
}
// -----------------------------------------------------------------------------
std::uint64_t OD3D12Context::getId(void) const
{
   return m_pImpl->getObjectId();
}
// -----------------------------------------------------------------------------
bool OD3D12Context::initialize(std::uint32_t widthPx, std::uint32_t heightPx)
{
   return m_pImpl->initialize(widthPx, heightPx);
}
// -----------------------------------------------------------------------------
bool OD3D12Context::deinitialize(void)
{
   return m_pImpl->deinitialize();
}
// -----------------------------------------------------------------------------
bool OD3D12Context::isInitialized(void) const
{
   return m_pImpl->m_initialized;
}
// -----------------------------------------------------------------------------
bool OD3D12Context::resize(std::uint32_t widthPx, std::uint32_t heightPx)
{
   return m_pImpl->resize(widthPx, heightPx);
}
// -----------------------------------------------------------------------------
void OD3D12Context::beginFrameForSlot(std::uint32_t slot)
{
   m_pImpl->beginFrameForSlot(slot);
}
// -----------------------------------------------------------------------------
void OD3D12Context::beginSceneInto(D3D12_CPU_DESCRIPTOR_HANDLE rtv, const float clearColor[4])
{
   m_pImpl->beginSceneInto(rtv, clearColor);
}
// -----------------------------------------------------------------------------
void OD3D12Context::setFullViewport(void)
{
   m_pImpl->setViewport();
}
// -----------------------------------------------------------------------------
void OD3D12Context::transitionDepth(ID3D12GraphicsCommandList* cmd, D3D12_RESOURCE_STATES newState)
{
   m_pImpl->transitionDepth(cmd, newState);
}
// -----------------------------------------------------------------------------
std::uint64_t OD3D12Context::closeExecuteAndSignalProduce(void)
{
   return m_pImpl->closeExecuteAndSignalProduce();
}
// -----------------------------------------------------------------------------
std::mutex& OD3D12Context::submissionMutex(void)
{
   return m_pImpl->m_queueLock;
}
// -----------------------------------------------------------------------------
void OD3D12Context::waitForGpu(void)
{
   m_pImpl->waitForGpu();
}
// -----------------------------------------------------------------------------
bool OD3D12Context::beginUpload(void)
{
   return m_pImpl->beginUpload();
}
// -----------------------------------------------------------------------------
winrt::com_ptr<ID3D12Resource> OD3D12Context::createBuffer(const void* data, std::uint64_t bytes, D3D12_RESOURCE_STATES finalState)
{
   return m_pImpl->createBuffer(data, bytes, finalState);
}
// -----------------------------------------------------------------------------
winrt::com_ptr<ID3D12Resource> OD3D12Context::createTexture(const void* bgra, std::uint32_t width, std::uint32_t height, std::uint32_t srcStride)
{
   return m_pImpl->createTexture(bgra, width, height, srcStride);
}
// -----------------------------------------------------------------------------
bool OD3D12Context::uploadIntoSubresource(ID3D12Resource* dst, std::uint32_t subresource, const void* bgra, std::uint32_t height, std::uint32_t srcStride)
{
   return m_pImpl->uploadIntoSubresource(dst, subresource, bgra, height, srcStride);
}
// -----------------------------------------------------------------------------
void OD3D12Context::barrierUpload(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after)
{
   m_pImpl->barrierUpload(resource, before, after);
}
// -----------------------------------------------------------------------------
bool OD3D12Context::endUpload(void)
{
   return m_pImpl->endUpload();
}
// -----------------------------------------------------------------------------
ID3D12Device* OD3D12Context::device(void) const
{
   return m_pImpl->m_device.get();
}
// -----------------------------------------------------------------------------
ID3D12GraphicsCommandList* OD3D12Context::commandList(void) const
{
   return m_pImpl->m_commandList.get();
}
// -----------------------------------------------------------------------------
std::uint32_t OD3D12Context::frameIndex(void) const
{
   return m_pImpl->m_currentSlot;
}
// -----------------------------------------------------------------------------
DXGI_FORMAT OD3D12Context::backBufferFormat(void) const
{
   return Impl::k_backBufferFormat;
}
// -----------------------------------------------------------------------------
DXGI_FORMAT OD3D12Context::depthFormat(void) const
{
   return Impl::k_depthFormat;
}
// -----------------------------------------------------------------------------
DXGI_FORMAT OD3D12Context::depthSrvFormat(void) const
{
   return Impl::k_depthSrvFormat;
}
// -----------------------------------------------------------------------------
ID3D12Resource* OD3D12Context::depth(void) const
{
   return m_pImpl->m_depth.get();
}
// -----------------------------------------------------------------------------
D3D12_CPU_DESCRIPTOR_HANDLE OD3D12Context::depthDsv(void) const
{
   return m_pImpl->m_dsvHeap->GetCPUDescriptorHandleForHeapStart();
}
// -----------------------------------------------------------------------------
D3D12_CPU_DESCRIPTOR_HANDLE OD3D12Context::depthSrv(void) const
{
   return m_pImpl->m_depthSrvHeap->GetCPUDescriptorHandleForHeapStart();
}
// -----------------------------------------------------------------------------
std::uint32_t OD3D12Context::width(void) const
{
   return m_pImpl->m_width;
}
// -----------------------------------------------------------------------------
std::uint32_t OD3D12Context::height(void) const
{
   return m_pImpl->m_height;
}
// -----------------------------------------------------------------------------
ID3D12CommandQueue* OD3D12Context::queue(void) const
{
   return m_pImpl->m_queue.get();
}
// -----------------------------------------------------------------------------
ID3D12Fence* OD3D12Context::fence(void) const
{
   return m_pImpl->m_fence.get();
}
// -----------------------------------------------------------------------------
