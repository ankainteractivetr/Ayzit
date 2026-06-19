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

#ifndef ANKA_GRAPHICS_D3D12_D3D12COMMON_HPP
#define ANKA_GRAPHICS_D3D12_D3D12COMMON_HPP

#include <d3d12.h>

#include <cstdint>

// Tiny, dependency-free Direct3D 12 helpers. The official samples lean on
// d3dx12.h (a separate package); these few inline builders cover everything this
// renderer needs — a resource barrier, the two heap kinds, a buffer/texture
// description and constant-buffer alignment — without pulling in that header.
namespace anka::Graphics::D3D12
{
   // A back buffer flips between RENDER_TARGET and PRESENT, an uploaded resource
   // from COPY_DEST to its read state; this builds the transition barrier both use.
   inline D3D12_RESOURCE_BARRIER transition(ID3D12Resource* resource,
                                            D3D12_RESOURCE_STATES before,
                                            D3D12_RESOURCE_STATES after)
   {
      D3D12_RESOURCE_BARRIER barrier {};
      barrier.Type                   = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
      barrier.Flags                  = D3D12_RESOURCE_BARRIER_FLAG_NONE;
      barrier.Transition.pResource   = resource;
      barrier.Transition.StateBefore = before;
      barrier.Transition.StateAfter  = after;
      barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;

      return barrier;
   }

   // DEFAULT for GPU-resident resources, UPLOAD for the staging buffers that feed
   // them (and for constant buffers the CPU writes every frame).
   inline D3D12_HEAP_PROPERTIES heapProperties(D3D12_HEAP_TYPE type)
   {
      D3D12_HEAP_PROPERTIES properties {};
      properties.Type                 = type;
      properties.CPUPageProperty      = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
      properties.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;

      return properties;
   }

   // A linear buffer (vertices, indices, constants, a texture upload staging area):
   // one row of bytes, layout fixed by the runtime.
   inline D3D12_RESOURCE_DESC bufferDescription(std::uint64_t bytes)
   {
      D3D12_RESOURCE_DESC description {};
      description.Dimension        = D3D12_RESOURCE_DIMENSION_BUFFER;
      description.Width            = bytes;
      description.Height           = 1;
      description.DepthOrArraySize = 1;
      description.MipLevels        = 1;
      description.Format           = DXGI_FORMAT_UNKNOWN;
      description.SampleDesc.Count = 1;
      description.Layout           = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

      return description;
   }

   // A single-mip 2D texture in the given format — what every decoded model
   // texture is uploaded into.
   inline D3D12_RESOURCE_DESC texture2DDescription(DXGI_FORMAT format, std::uint32_t width, std::uint32_t height)
   {
      D3D12_RESOURCE_DESC description {};
      description.Dimension        = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
      description.Width            = width;
      description.Height           = height;
      description.DepthOrArraySize = 1;
      description.MipLevels        = 1;
      description.Format           = format;
      description.SampleDesc.Count = 1;
      description.Layout           = D3D12_TEXTURE_LAYOUT_UNKNOWN;

      return description;
   }

   // Round 'value' up to the next multiple of 'alignment' (a power of two). Used
   // for the 256-byte constant-buffer and texture-row pitch requirements.
   inline std::uint64_t alignUp(std::uint64_t value, std::uint64_t alignment)
   {
      return (value + alignment - 1) & ~(alignment - 1);
   }
}

#endif // ANKA_GRAPHICS_D3D12_D3D12COMMON_HPP
