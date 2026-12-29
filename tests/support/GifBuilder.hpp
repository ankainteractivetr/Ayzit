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

#ifndef AYZIT_TESTS_GIF_BUILDER_HPP
#define AYZIT_TESTS_GIF_BUILDER_HPP

#include <cstdint>
#include <string>

namespace ayzit::Tests
{
   // The palette every generated GIF uses.
   enum class GifColor : std::uint8_t { Black, Red, Green, Blue };

   struct GifFrame
   {
      std::uint16_t left {0};
      std::uint16_t top {0};
      std::uint16_t width {1};
      std::uint16_t height {1};
      GifColor      color {GifColor::Red};
      std::uint16_t delay {0};      // hundredths of a second
      std::uint8_t  disposal {0};   // 1 keep, 2 background, 3 previous
      int           transparentColumns {0};   // this many columns on the left are see-through
   };

   // Builder: writes animated GIF files frame by frame, with every timing and disposal field
   // under the test's control.
   class GifBuilder final
   {
      public:
         GifBuilder(std::uint16_t width, std::uint16_t height);

         GifBuilder& loops(std::uint16_t count);   // without this call the file has no loop block
         GifBuilder& frame(const GifFrame& frame);

         std::string build(void) const { return m_bytes + ';'; }

      private:
         std::string m_bytes;
   };
}

#endif // !AYZIT_TESTS_GIF_BUILDER_HPP
