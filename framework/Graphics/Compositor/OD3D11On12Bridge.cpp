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
#include "OD3D11On12Bridge.hpp"

#include <d3d11on12.h>
#include <d2d1_1.h>
#include <dwrite.h>
#include <dxgi.h>

using namespace anka::Graphics::Compositor;


// -----------------------------------------------------------------------------
// OD3D11On12Bridge::Impl Definition
// -----------------------------------------------------------------------------
struct OD3D11On12Bridge::Impl
{
   bool m_initialized {false};

   winrt::com_ptr<ID3D11Device>        m_d3d11;
   winrt::com_ptr<ID3D11On12Device>    m_on12;
   winrt::com_ptr<ID3D11DeviceContext> m_context11;

   winrt::com_ptr<ID2D1Factory1>       m_d2dFactory;
   winrt::com_ptr<ID2D1Device>         m_d2dDevice;
   winrt::com_ptr<ID2D1DeviceContext>  m_d2dContext;
   winrt::com_ptr<IDWriteFactory>      m_dwrite;

   UINT deviceFlags(void) const
   {
      UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#if defined(_DEBUG)
      flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
      return flags;
   }

   void createDevice(ID3D12Device* device, ID3D12CommandQueue* queue)
   {
      IUnknown* queues[] = {queue};
      const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};

      winrt::check_hresult(D3D11On12CreateDevice(device, deviceFlags(), levels, _countof(levels),
         queues, 1, 0, m_d3d11.put(), m_context11.put(), nullptr));
      m_on12 = m_d3d11.as<ID3D11On12Device>();
   }

   D2D1_FACTORY_OPTIONS factoryOptions(void) const
   {
      D2D1_FACTORY_OPTIONS options {};
#if defined(_DEBUG)
      options.debugLevel = D2D1_DEBUG_LEVEL_INFORMATION;
#endif
      return options;
   }

   void createDirect2D(void)
   {
      const winrt::com_ptr<IDXGIDevice> dxgiDevice = m_d3d11.as<IDXGIDevice>();
      const D2D1_FACTORY_OPTIONS options = factoryOptions();

      winrt::check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &options, m_d2dFactory.put_void()));
      winrt::check_hresult(m_d2dFactory->CreateDevice(dxgiDevice.get(), m_d2dDevice.put()));
      winrt::check_hresult(m_d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, m_d2dContext.put()));
   }

   void createDirectWrite(void)
   {
      winrt::check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
         reinterpret_cast<IUnknown**>(m_dwrite.put())));
   }

   bool initialize(ID3D12Device* device, ID3D12CommandQueue* queue)
   {
      if (m_initialized)
         return true;

      createDevice(device, queue);
      createDirect2D();
      createDirectWrite();

      m_initialized = true;
      return true;
   }

   void deinitialize(void)
   {
      m_d2dContext = nullptr;
      m_d2dDevice = nullptr;
      m_d2dFactory = nullptr;
      m_dwrite = nullptr;
      m_on12 = nullptr;
      m_context11 = nullptr;
      m_d3d11 = nullptr;
      m_initialized = false;
   }

   D3D11_RESOURCE_FLAGS resourceFlags(UINT bindFlags) const
   {
      D3D11_RESOURCE_FLAGS flags {};
      flags.BindFlags = bindFlags;

      return flags;
   }

   winrt::com_ptr<ID3D11Resource> wrap(ID3D12Resource* resource, UINT bindFlags,
                                       D3D12_RESOURCE_STATES inState, D3D12_RESOURCE_STATES outState)
   {
      const D3D11_RESOURCE_FLAGS flags = resourceFlags(bindFlags);

      winrt::com_ptr<ID3D11Resource> wrapped;
      winrt::check_hresult(m_on12->CreateWrappedResource(resource, &flags, inState, outState, IID_PPV_ARGS(wrapped.put())));
      return wrapped;
   }

   D2D1_BITMAP_PROPERTIES1 bitmapProps(DXGI_FORMAT format, bool asTarget) const
   {
      D2D1_BITMAP_PROPERTIES1 props {};
      props.pixelFormat.format    = format;
      props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_IGNORE;
      props.dpiX                  = 96.0f;
      props.dpiY                  = 96.0f;
      props.bitmapOptions         = asTarget ? (D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW)
                                             : D2D1_BITMAP_OPTIONS_NONE;
      return props;
   }

   winrt::com_ptr<ID2D1Bitmap1> bitmapFor(ID3D11Resource* wrapped, DXGI_FORMAT format, bool asTarget)
   {
      winrt::com_ptr<IDXGISurface> surface;
      winrt::check_hresult(wrapped->QueryInterface(IID_PPV_ARGS(surface.put())));

      const D2D1_BITMAP_PROPERTIES1 props = bitmapProps(format, asTarget);
      winrt::com_ptr<ID2D1Bitmap1> bitmap;
      winrt::check_hresult(m_d2dContext->CreateBitmapFromDxgiSurface(surface.get(), &props, bitmap.put()));
      return bitmap;
   }
};


// -----------------------------------------------------------------------------
// OD3D11On12Bridge Implementation
// -----------------------------------------------------------------------------
OD3D11On12Bridge::OD3D11On12Bridge() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OD3D11On12Bridge::~OD3D11On12Bridge() noexcept = default;
// -----------------------------------------------------------------------------
bool OD3D11On12Bridge::initialize(ID3D12Device* device, ID3D12CommandQueue* queue)
{
   return m_pImpl->initialize(device, queue);
}
// -----------------------------------------------------------------------------
void OD3D11On12Bridge::deinitialize(void)
{
   m_pImpl->deinitialize();
}
// -----------------------------------------------------------------------------
bool OD3D11On12Bridge::isInitialized(void) const
{
   return m_pImpl->m_initialized;
}
// -----------------------------------------------------------------------------
ID2D1DeviceContext* OD3D11On12Bridge::d2dContext(void) const
{
   return m_pImpl->m_d2dContext.get();
}
// -----------------------------------------------------------------------------
IDWriteFactory* OD3D11On12Bridge::dwriteFactory(void) const
{
   return m_pImpl->m_dwrite.get();
}
// -----------------------------------------------------------------------------
winrt::com_ptr<ID3D11Resource> OD3D11On12Bridge::wrap(ID3D12Resource* resource, UINT bindFlags,
                                                      D3D12_RESOURCE_STATES inState, D3D12_RESOURCE_STATES outState)
{
   return m_pImpl->wrap(resource, bindFlags, inState, outState);
}
// -----------------------------------------------------------------------------
winrt::com_ptr<ID2D1Bitmap1> OD3D11On12Bridge::bitmapFor(ID3D11Resource* wrapped, DXGI_FORMAT format, bool asTarget)
{
   return m_pImpl->bitmapFor(wrapped, format, asTarget);
}
// -----------------------------------------------------------------------------
void OD3D11On12Bridge::acquire(ID3D11Resource* const* wrapped, unsigned int count)
{
   m_pImpl->m_on12->AcquireWrappedResources(wrapped, count);
}
// -----------------------------------------------------------------------------
void OD3D11On12Bridge::release(ID3D11Resource* const* wrapped, unsigned int count)
{
   m_pImpl->m_on12->ReleaseWrappedResources(wrapped, count);
}
// -----------------------------------------------------------------------------
void OD3D11On12Bridge::flush(void)
{
   m_pImpl->m_context11->Flush();
}
// -----------------------------------------------------------------------------
