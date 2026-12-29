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

#ifndef AYZIT_TESTS_OFFSCREEN_CANVAS_HPP
#define AYZIT_TESTS_OFFSCREEN_CANVAS_HPP

#include "support/Pixels.hpp"

#include <d2d1_1.h>
#include <dwrite.h>

#include <functional>
#include <memory>

namespace ayzit::Tests
{
   // An off-screen Direct2D device context that overlay classes draw on in software. The
   // tests then ask where ink appeared, which stays true across fonts and drivers.
   class OffscreenCanvas final
   {
      public:
         using Painter = std::function<void(ID2D1DeviceContext*, IDWriteFactory*)>;

         OffscreenCanvas(std::uint32_t width, std::uint32_t height);
         ~OffscreenCanvas() noexcept;

         // Clears to transparent, paints and reads the pixels back.
         const std::vector<Pixel>& paint(const Painter& painter);

         Pixel at(int x, int y) const;

         // Pixels inside the rectangle that are not fully transparent.
         int inkIn(const D2D1_RECT_F& area) const;

      private:
         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // !AYZIT_TESTS_OFFSCREEN_CANVAS_HPP
