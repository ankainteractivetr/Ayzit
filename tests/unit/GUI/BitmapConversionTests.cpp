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

#include "framework/GUI/Presentation/BitmapConversion.hpp"
#include "framework/Graphics/Image/DecodedImage.hpp"

#include <cstring>

using anka::Graphics::Image::DecodedImage;
using anka::GUI::Presentation::BitmapConversion::toWriteableBitmap;

namespace
{
   std::vector<std::byte> ramp(std::size_t size)
   {
      std::vector<std::byte> bytes(size);
      for (std::size_t i {0}; i < size; ++i)
         bytes[i] = static_cast<std::byte>(i);

      return bytes;
   }
}

TEST(BitmapConversionTest, AnEmptyImageGivesNoBitmap)
{
   EXPECT_FALSE(static_cast<bool>(toWriteableBitmap(DecodedImage {})));
}

TEST(BitmapConversionTest, CopiesSizeAndPixels)
{
   const std::vector<std::byte> pixels {ramp(3 * 2 * 4)};
   const auto                   bitmap = toWriteableBitmap({pixels, 3, 2, 12});

   ASSERT_TRUE(static_cast<bool>(bitmap));
   EXPECT_EQ(3, bitmap.PixelWidth());
   EXPECT_EQ(2, bitmap.PixelHeight());
   EXPECT_EQ(0, std::memcmp(pixels.data(), bitmap.PixelBuffer().data(), pixels.size()));
   EXPECT_EQ(1, bitmap.invalidations());   // without it XAML keeps showing the old content
}

// A stride with padding produces more bytes than the bitmap holds.
TEST(BitmapConversionTest, NeverWritesBeyondTheBitmap)
{
   const auto bitmap = toWriteableBitmap({ramp(2 * 64), 1, 2, 64});

   EXPECT_EQ(8u, bitmap.PixelBuffer().Capacity());
}

// The bitmap is tightly packed, so every row has to be moved up over the padding before it.
TEST(BitmapConversionTest, RowPaddingIsRemoved)
{
   constexpr std::size_t        k_stride {20};
   const std::vector<std::byte> pixels {ramp(3 * k_stride)};
   const auto                   bitmap = toWriteableBitmap({pixels, 2, 3, k_stride});

   for (std::size_t row {0}; row < 3; ++row)
      EXPECT_EQ(0, std::memcmp(pixels.data() + row * k_stride, bitmap.PixelBuffer().data() + row * 8, 8)) << row;
}
