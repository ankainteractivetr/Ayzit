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

#ifndef ANKA_GRAPHICS_COMPOSITOR_OD3D11ON12BRIDGE_HPP
#define ANKA_GRAPHICS_COMPOSITOR_OD3D11ON12BRIDGE_HPP

#include <d3d12.h>
#include <winrt/base.h>

#include <memory>

struct ID3D11Resource;
struct ID2D1Bitmap1;
struct ID2D1DeviceContext;
struct IDWriteFactory;

namespace anka::Graphics::Compositor
{
   // The one place that bridges Direct3D 12 to Direct2D. It layers an ID3D11On12Device
   // over the EXISTING D3D12 device + command queue (no second device, no shared
   // handles -- a single GPU), and builds a Direct2D device/context + a DirectWrite
   // factory on top, so Direct2D can draw onto, and sample from, the very same GPU
   // memory the D3D12 renderer produced. It hides every d3d11on12 / d2d1 detail (it is
   // the only translation unit that includes those headers) behind wrap / bitmap /
   // acquire / release / flush -- the Bridge pattern.
   //
   // Threading note: the On12 device + immediate context are NOT free-threaded and
   // acquire() flushes against the shared queue. Today the renderer's submit and the
   // compositor's acquire/flush/present run serially on the one UI thread, so they are
   // already serialized. Once scene rendering moves to a worker thread, a mutex MUST be
   // added around the two sides' queue submissions before that change lands.
   class OD3D11On12Bridge
   {
      public:

         OD3D11On12Bridge();
         ~OD3D11On12Bridge() noexcept;

         OD3D11On12Bridge(const OD3D11On12Bridge&) = delete;
         OD3D11On12Bridge& operator=(const OD3D11On12Bridge&) = delete;

         // Build the On12 + Direct2D + DirectWrite stack over the given device + queue.
         bool initialize(ID3D12Device* device, ID3D12CommandQueue* queue);
         void deinitialize(void);
         bool isInitialized(void) const;

         ID2D1DeviceContext* d2dContext(void) const;
         IDWriteFactory*     dwriteFactory(void) const;

         // Wrap a D3D12 resource as a D3D11 one usable by Direct2D. bindFlags is the
         // D3D11 bind usage (RENDER_TARGET for a D2D target, SHADER_RESOURCE for a D2D
         // source). inState is the state acquire() transitions the resource to (the
         // D2D-usable state); outState is the state release() returns it to (the state
         // the D3D12 side expects). The caller keeps the returned wrapper alive.
         winrt::com_ptr<ID3D11Resource> wrap(ID3D12Resource* resource, UINT bindFlags,
                                             D3D12_RESOURCE_STATES inState, D3D12_RESOURCE_STATES outState);

         // A Direct2D bitmap over a wrapped resource's DXGI surface. asTarget => the
         // bitmap can be SetTarget'd (Direct2D draws onto it); else it is a source for
         // DrawBitmap. 'format' must match the underlying resource.
         winrt::com_ptr<ID2D1Bitmap1> bitmapFor(ID3D11Resource* wrapped, DXGI_FORMAT format, bool asTarget);

         // Bracket Direct2D work that touches wrapped resources: acquire() hands them
         // to D3D11 (state -> inState), release() hands them back (state -> outState).
         void acquire(ID3D11Resource* const* wrapped, unsigned int count);
         void release(ID3D11Resource* const* wrapped, unsigned int count);

         // Submit the Direct2D / D3D11 commands to the shared queue (mandatory before
         // Present, else the composited frame is never recorded).
         void flush(void);

      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_COMPOSITOR_OD3D11ON12BRIDGE_HPP
