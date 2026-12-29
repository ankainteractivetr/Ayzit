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

#include "support/GifBuilder.hpp"

using ayzit::Tests::GifBuilder;
using ayzit::Tests::GifFrame;

namespace
{
   constexpr int k_clear {4};
   constexpr int k_end {5};
   constexpr int k_codeBits {3};
   constexpr int k_transparentIndex {0};

   std::string word(std::uint16_t value)
   {
      return {static_cast<char>(value & 0xFF), static_cast<char>(value >> 8)};
   }

   // Packs three-bit codes, least significant bit first.
   class CodeStream final
   {
      public:
         void put(int code)
         {
            m_buffer |= code << m_bits;
            m_bits   += k_codeBits;
            while (m_bits >= 8)
               flushByte();
         }

         std::string finish(void)
         {
            if (m_bits > 0)
               flushByte();
            return m_bytes;
         }

      private:
         void flushByte(void)
         {
            m_bytes  += static_cast<char>(m_buffer & 0xFF);
            m_buffer >>= 8;
            m_bits   -= 8;
         }

         std::string m_bytes;
         int         m_buffer {0};
         int         m_bits {0};
   };

   // LZW without compression: a clear code before every second pixel keeps the dictionary so
   // small that the code width never grows.
   std::string encodePixels(const GifFrame& frame)
   {
      CodeStream codes;
      for (int i {0}; i < frame.width * frame.height; ++i) {
         if (i % 2 == 0)
            codes.put(k_clear);
         codes.put(i % frame.width < frame.transparentColumns ? k_transparentIndex : static_cast<int>(frame.color));
      }
      codes.put(k_end);

      return codes.finish();
   }

   std::string subBlocks(const std::string& data)
   {
      std::string result;
      for (std::size_t at {0}; at < data.size(); at += 255) {
         const std::string block {data.substr(at, 255)};
         result += static_cast<char>(block.size()) + block;
      }

      return result + '\0';
   }
}

GifBuilder::GifBuilder(std::uint16_t width, std::uint16_t height) :
   m_bytes {"GIF89a" + word(width) + word(height) + std::string {"\x91\0\0", 3}}
{
   m_bytes += std::string {"\0\0\0\xFF\0\0\0\xFF\0\0\0\xFF", 12};
}

GifBuilder& GifBuilder::loops(std::uint16_t count)
{
   m_bytes += std::string {"!\xFF\x0B" "NETSCAPE2.0\x03\x01"} + word(count) + '\0';
   return *this;
}

GifBuilder& GifBuilder::frame(const GifFrame& frame)
{
   const char flags {static_cast<char>(frame.disposal << 2 | (frame.transparentColumns > 0 ? 1 : 0))};
   m_bytes += std::string {"!\xF9\x04"} + flags + word(frame.delay) + static_cast<char>(k_transparentIndex) + '\0';
   m_bytes += ',' + word(frame.left) + word(frame.top) + word(frame.width) + word(frame.height) + '\0';
   m_bytes += '\x02' + subBlocks(encodePixels(frame));
   return *this;
}
