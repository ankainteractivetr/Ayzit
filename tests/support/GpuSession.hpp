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

#ifndef AYZIT_TESTS_GPU_SESSION_HPP
#define AYZIT_TESTS_GPU_SESSION_HPP

#include "framework/Graphics/D3D12/OD3D12Context.hpp"
#include "framework/Graphics/Renderer/RenderView.hpp"
#include "support/Pixels.hpp"

#include <functional>
#include <memory>

namespace ayzit::Tests
{
   // One frame's pixels, read back from the GPU as RGBA.
   class Picture final
   {
      public:
         Picture(std::vector<Pixel> pixels, std::uint32_t width) : m_pixels {std::move(pixels)}, m_width {width} {}

         Pixel at(std::uint32_t x, std::uint32_t y) const { return m_pixels.at(std::size_t {y} * m_width + x); }

         // How many pixels differ from 'other' by more than 'tolerance' in any channel. GPUs
         // may round differently, so equality is never demanded exactly.
         std::size_t differences(const Picture& other, int tolerance = 2) const;

         std::size_t size(void) const { return m_pixels.size(); }

      private:
         std::vector<Pixel> m_pixels;
         std::uint32_t      m_width;
   };

   // Copies an R8G8B8A8 texture to the CPU. 'state' is the state it is in and returns to.
   Picture readBack(anka::Graphics::D3D12::OD3D12Context& context, ID3D12Resource* texture, D3D12_RESOURCE_STATES state);

   // Errors the Direct3D debug layer has reported so far, joined to one text. Always empty in
   // Release, where the layer is off.
   std::string validationErrors(ID3D12Device* device);

   // Drives the real 3D renderer without a window: a frame goes into a shared ring slot, the
   // way the render worker does it, and comes back as a Picture.
   class OffscreenRenderer final
   {
      public:
         OffscreenRenderer(std::uint32_t width, std::uint32_t height);
         ~OffscreenRenderer() noexcept;

         void    resize(std::uint32_t width, std::uint32_t height);
         Picture render(const anka::Graphics::Renderer::RenderView& view, std::uint32_t slot = 0);

      private:
         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // !AYZIT_TESTS_GPU_SESSION_HPP
