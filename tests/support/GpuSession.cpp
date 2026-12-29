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

#include "support/GpuSession.hpp"

#include "framework/Graphics/Compositor/OSharedFrameRing.hpp"
#include "framework/Graphics/D3D12/D3D12Common.hpp"
#include "framework/Graphics/Renderer/O3DRenderer.hpp"

#include <d3d12sdklayers.h>

#include <cstdlib>

using namespace anka::Graphics::D3D12;
using anka::Graphics::Compositor::OSharedFrameRing;
using anka::Graphics::Renderer::O3DRenderer;
using anka::Graphics::Renderer::RenderView;
using ayzit::Tests::OffscreenRenderer;
using ayzit::Tests::Picture;
using ayzit::Tests::Pixel;

namespace
{
   using Footprint = D3D12_PLACED_SUBRESOURCE_FOOTPRINT;

   winrt::com_ptr<ID3D12Resource> createReadBackBuffer(ID3D12Device* device, std::uint64_t bytes)
   {
      const D3D12_HEAP_PROPERTIES    heap {heapProperties(D3D12_HEAP_TYPE_READBACK)};
      const D3D12_RESOURCE_DESC      description {bufferDescription(bytes)};
      winrt::com_ptr<ID3D12Resource> buffer;
      winrt::check_hresult(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &description,
         D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(buffer.put())));

      return buffer;
   }

   void recordCopy(ID3D12GraphicsCommandList* list, ID3D12Resource* texture, ID3D12Resource* buffer, const Footprint& footprint, D3D12_RESOURCE_STATES state)
   {
      const D3D12_RESOURCE_BARRIER before {transition(texture, state, D3D12_RESOURCE_STATE_COPY_SOURCE)};
      const D3D12_RESOURCE_BARRIER after {transition(texture, D3D12_RESOURCE_STATE_COPY_SOURCE, state)};
      const D3D12_TEXTURE_COPY_LOCATION source {.pResource = texture, .Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, .SubresourceIndex = 0};
      const D3D12_TEXTURE_COPY_LOCATION target {.pResource = buffer, .Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, .PlacedFootprint = footprint};

      list->ResourceBarrier(1, &before);
      list->CopyTextureRegion(&target, 0, 0, 0, &source, nullptr);
      list->ResourceBarrier(1, &after);
   }

   Footprint footprintOf(ID3D12Device* device, ID3D12Resource* texture, std::uint64_t& bytes)
   {
      Footprint                 footprint {};
      const D3D12_RESOURCE_DESC description {texture->GetDesc()};
      device->GetCopyableFootprints(&description, 0, 1, 0, &footprint, nullptr, nullptr, &bytes);

      return footprint;
   }

   std::vector<Pixel> copyRows(ID3D12Resource* buffer, const Footprint& footprint)
   {
      const std::uint32_t width {footprint.Footprint.Width};
      std::vector<Pixel>  pixels;
      std::uint8_t*       bytes {nullptr};
      winrt::check_hresult(buffer->Map(0, nullptr, reinterpret_cast<void**>(&bytes)));
      for (std::uint32_t y {0}; y < footprint.Footprint.Height; ++y)
         for (std::uint32_t x {0}; x < width; ++x) {
            const std::uint8_t* rgba {bytes + std::size_t {y} * footprint.Footprint.RowPitch + x * 4};
            pixels.push_back({rgba[2], rgba[1], rgba[0], rgba[3]});
         }
      buffer->Unmap(0, nullptr);

      return pixels;
   }

   // Direct3D 11 on 12 probes every wrapped resource for sharing and logs this as an error,
   // even for correct calls. It says nothing about the code under test.
   bool isNoise(std::string_view text) { return text.find("ReflectSharedProperties") != std::string_view::npos; }

   std::string messageAt(ID3D12InfoQueue* queue, UINT64 index)
   {
      SIZE_T length {0};
      queue->GetMessage(index, nullptr, &length);
      std::vector<std::byte> storage(length);
      auto* message = reinterpret_cast<D3D12_MESSAGE*>(storage.data());
      if (FAILED(queue->GetMessage(index, message, &length)) || message->Severity > D3D12_MESSAGE_SEVERITY_ERROR)
         return {};

      return isNoise(message->pDescription) ? std::string {} : std::string {message->pDescription} + "\n";
   }

   int channelDistance(const Pixel& a, const Pixel& b)
   {
      return (std::max)({std::abs(a.red - b.red), std::abs(a.green - b.green), std::abs(a.blue - b.blue)});
   }
}

std::size_t Picture::differences(const Picture& other, int tolerance) const
{
   std::size_t count {0};
   for (std::size_t i {0}; i < m_pixels.size(); ++i)
      count += channelDistance(m_pixels[i], other.m_pixels.at(i)) > tolerance ? 1 : 0;

   return count;
}

Picture ayzit::Tests::readBack(OD3D12Context& context, ID3D12Resource* texture, D3D12_RESOURCE_STATES state)
{
   std::uint64_t   bytes {0};
   const Footprint footprint {footprintOf(context.device(), texture, bytes)};
   const auto      buffer = createReadBackBuffer(context.device(), bytes);

   context.waitForGpu();
   context.beginFrameForSlot(0);
   recordCopy(context.commandList(), texture, buffer.get(), footprint, state);
   context.closeExecuteAndSignalProduce();
   context.waitForGpu();

   return {copyRows(buffer.get(), footprint), footprint.Footprint.Width};
}

std::string ayzit::Tests::validationErrors(ID3D12Device* device)
{
   std::string                    text;
   winrt::com_ptr<ID3D12InfoQueue> queue;
   if (device == nullptr || FAILED(device->QueryInterface(IID_PPV_ARGS(queue.put()))))
      return text;

   for (UINT64 i {0}; i < queue->GetNumStoredMessages(); ++i)
      text += messageAt(queue.get(), i);

   return text;
}

// ---------------------------------------------------------------------------------------

struct OffscreenRenderer::Impl
{
   O3DRenderer&     renderer {O3DRenderer::getInstance()};
   OD3D12Context&   context {OD3D12Context::getInstance()};
   OSharedFrameRing ring;
};

OffscreenRenderer::OffscreenRenderer(std::uint32_t width, std::uint32_t height) :
   m_pImpl {std::make_unique<Impl>()}
{
   resize(width, height);
}

OffscreenRenderer::~OffscreenRenderer() noexcept
{
   m_pImpl->context.waitForGpu();
   m_pImpl->ring.release();
   m_pImpl->renderer.deinitialize();
}

void OffscreenRenderer::resize(std::uint32_t width, std::uint32_t height)
{
   if (!m_pImpl->renderer.resize(width, height) || !m_pImpl->ring.rebuild(m_pImpl->context.device(), width, height))
      throw std::runtime_error {"The 3D renderer did not start"};
}

Picture OffscreenRenderer::render(const RenderView& view, std::uint32_t slot)
{
   m_pImpl->context.beginFrameForSlot(slot);
   m_pImpl->renderer.recordScene(view, m_pImpl->ring.rtv(slot));
   m_pImpl->context.closeExecuteAndSignalProduce();
   m_pImpl->context.waitForGpu();

   return readBack(m_pImpl->context, m_pImpl->ring.resource(slot), D3D12_RESOURCE_STATE_RENDER_TARGET);
}
