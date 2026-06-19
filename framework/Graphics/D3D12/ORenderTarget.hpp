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

#ifndef ANKA_GRAPHICS_D3D12_ORENDERTARGET_HPP
#define ANKA_GRAPHICS_D3D12_ORENDERTARGET_HPP

#include <d3d12.h>
#include <winrt/base.h>

namespace anka::Graphics::D3D12
{
   // One offscreen render target the pool owns: the resource, its format, the resource
   // state it currently sits in (the pool caches this so a transition only emits a
   // barrier when the state actually changes), its render target view, and a non-shader-
   // visible shader-resource view a pass copies into the frame descriptor ring to sample
   // the target. A plain bundle -- the pool is the single owner of these and their
   // lifetime.
   struct ORenderTarget
   {
      winrt::com_ptr<ID3D12Resource> resource;
      DXGI_FORMAT                    format {DXGI_FORMAT_UNKNOWN};
      D3D12_RESOURCE_STATES          state {D3D12_RESOURCE_STATE_COMMON};
      D3D12_CPU_DESCRIPTOR_HANDLE    rtv {};   // RTV heap (the pool's)
      D3D12_CPU_DESCRIPTOR_HANDLE    srv {};   // CPU-only SRV source heap (the pool's)
   };
}

#endif // ANKA_GRAPHICS_D3D12_ORENDERTARGET_HPP
