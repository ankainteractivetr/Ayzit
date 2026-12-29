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

#include "support/OffscreenCanvas.hpp"

#include <wincodec.h>

using ayzit::Tests::OffscreenCanvas;
using ayzit::Tests::Pixel;

struct OffscreenCanvas::Impl
{
   std::uint32_t                      width;
   std::uint32_t                      height;
   std::vector<Pixel>                 pixels;
   winrt::com_ptr<IWICBitmap>         sheet;
   winrt::com_ptr<ID2D1DeviceContext> context;
   winrt::com_ptr<IDWriteFactory>     dwrite;

   Impl(std::uint32_t w, std::uint32_t h) :
      width {w}, height {h}, pixels(std::size_t {w} * h)
   {
      winrt::com_ptr<IWICImagingFactory> wic;
      winrt::check_hresult(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic.put())));
      winrt::check_hresult(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, sheet.put()));
      winrt::check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(dwrite.put())));
      createContext();
   }

   // The target of a WIC bitmap is a full device context on every supported Windows.
   void createContext(void)
   {
      winrt::com_ptr<ID2D1Factory>      factory;
      winrt::com_ptr<ID2D1RenderTarget> target;
      winrt::check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.put()));
      winrt::check_hresult(factory->CreateWicBitmapRenderTarget(sheet.get(), D2D1::RenderTargetProperties(), target.put()));
      context = target.as<ID2D1DeviceContext>();
   }
};

OffscreenCanvas::OffscreenCanvas(std::uint32_t width, std::uint32_t height) :
   m_pImpl {std::make_unique<Impl>(width, height)}
{}

OffscreenCanvas::~OffscreenCanvas() noexcept = default;

const std::vector<Pixel>& OffscreenCanvas::paint(const Painter& painter)
{
   m_pImpl->context->BeginDraw();
   m_pImpl->context->Clear(D2D1_COLOR_F {});
   painter(m_pImpl->context.get(), m_pImpl->dwrite.get());
   winrt::check_hresult(m_pImpl->context->EndDraw());

   std::vector<Pixel>& pixels {m_pImpl->pixels};
   winrt::check_hresult(m_pImpl->sheet->CopyPixels(nullptr, m_pImpl->width * 4, static_cast<UINT>(pixels.size() * 4), reinterpret_cast<BYTE*>(pixels.data())));
   return pixels;
}

Pixel OffscreenCanvas::at(int x, int y) const
{
   return m_pImpl->pixels.at(static_cast<std::size_t>(y) * m_pImpl->width + x);
}

int OffscreenCanvas::inkIn(const D2D1_RECT_F& area) const
{
   const int right {(std::min)(static_cast<int>(area.right), static_cast<int>(m_pImpl->width))};
   const int bottom {(std::min)(static_cast<int>(area.bottom), static_cast<int>(m_pImpl->height))};
   int       count {0};
   for (int y {(std::max)(0, static_cast<int>(area.top))}; y < bottom; ++y)
      for (int x {(std::max)(0, static_cast<int>(area.left))}; x < right; ++x)
         count += at(x, y).alpha != 0 ? 1 : 0;

   return count;
}
