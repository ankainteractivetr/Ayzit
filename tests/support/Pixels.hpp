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

#ifndef AYZIT_TESTS_PIXELS_HPP
#define AYZIT_TESTS_PIXELS_HPP

#include "framework/Graphics/Image/ImageSequence.hpp"

#include <array>
#include <cstdint>
#include <ostream>
#include <vector>

namespace ayzit::Tests
{
   // One BGRA pixel that compares and prints, so a failed test shows the color it found.
   struct Pixel
   {
      std::uint8_t blue {0};
      std::uint8_t green {0};
      std::uint8_t red {0};
      std::uint8_t alpha {0};

      bool operator==(const Pixel&) const = default;
   };

   inline std::ostream& operator<<(std::ostream& stream, const Pixel& pixel)
   {
      return stream << "bgra(" << int {pixel.blue} << ", " << int {pixel.green} << ", " << int {pixel.red} << ", " << int {pixel.alpha} << ")";
   }

   inline constexpr Pixel k_clearPixel {};
   inline constexpr Pixel k_redPixel {0, 0, 255, 255};
   inline constexpr Pixel k_greenPixel {0, 255, 0, 255};
   inline constexpr Pixel k_bluePixel {255, 0, 0, 255};

   inline Pixel pixelAt(const anka::Graphics::Image::DecodedImage& image, std::uint32_t x, std::uint32_t y)
   {
      const auto* row = static_cast<const std::uint8_t*>(image.pixels()) + std::size_t {y} * image.stride();
      return {row[x * 4], row[x * 4 + 1], row[x * 4 + 2], row[x * 4 + 3]};
   }

   // An image filled with one color; 'padding' extra bytes follow every row.
   inline anka::Graphics::Image::DecodedImage solidImage(std::uint32_t width, std::uint32_t height, Pixel color, std::uint32_t padding = 0)
   {
      const std::uint32_t    stride {width * 4 + padding};
      std::vector<std::byte> pixels(std::size_t {stride} * height, std::byte {0xCD});
      const std::array<std::uint8_t, 4> bytes {color.blue, color.green, color.red, color.alpha};
      for (std::uint32_t y {0}; y < height; ++y)
         for (std::uint32_t i {0}; i < width * 4; ++i)
            pixels[std::size_t {y} * stride + i] = static_cast<std::byte>(bytes[i % 4]);

      return {std::move(pixels), width, height, stride};
   }
}

#endif // !AYZIT_TESTS_PIXELS_HPP
