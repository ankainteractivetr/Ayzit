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

#include "framework/System/Clipboard/OImageClipboard.hpp"
#include "support/ObjectContract.hpp"
#include "support/win32/FakeClipboard.hpp"

#include <cstring>

using anka::Graphics::Image::DecodedImage;
using anka::System::Clipboard::OImageClipboard;
using ayzit::Tests::FakeClipboard;

namespace
{
   using Bytes = std::vector<std::byte>;
   using Log   = std::vector<std::string>;

   Bytes bytesOf(const std::vector<int>& values)
   {
      Bytes bytes;
      for (const int value : values)
         bytes.push_back(static_cast<std::byte>(value));

      return bytes;
   }

   class ImageClipboardTest : public testing::Test
   {
      protected:
         void SetUp() override { FakeClipboard::reset(); }

         bool copy(const DecodedImage& image, HWND owner = nullptr) { return OImageClipboard::getInstance().copyImage(image, owner); }

         // The pixel rows behind the header of a published format.
         Bytes pixels(UINT format, std::size_t headerSize) const
         {
            const Bytes& block {m_clipboard.content.at(format)};
            return {block.begin() + static_cast<std::ptrdiff_t>(headerSize), block.end()};
         }

         template <typename Header>
         Header header(UINT format) const
         {
            Header value {};
            std::memcpy(&value, m_clipboard.content.at(format).data(), sizeof(Header));
            return value;
         }

         FakeClipboard& m_clipboard {FakeClipboard::instance()};
   };
}

// ---------------------------------------------------------------------------------------

TEST_F(ImageClipboardTest, HonoursTheObjectContract)
{
   EXPECT_EQ(L"ImageClipboardObject", OImageClipboard::getInstance().getName());
   ayzit::Tests::expectObjectContract(OImageClipboard::getInstance());
}

// An empty image must not wipe what the user copied before.
TEST_F(ImageClipboardTest, EmptyImageLeavesTheClipboardAlone)
{
   EXPECT_FALSE(copy(DecodedImage {}));
   EXPECT_TRUE(m_clipboard.log.empty());
}

TEST_F(ImageClipboardTest, PublishesBothFormatsInOneSession)
{
   HWND owner {reinterpret_cast<HWND>(0x1234)};

   EXPECT_TRUE(copy({bytesOf({1, 2, 3, 255}), 1, 1, 4}, owner));
   EXPECT_EQ((Log {"open", "empty", "close"}), m_clipboard.log);
   EXPECT_EQ(owner, m_clipboard.owner);
   EXPECT_TRUE(m_clipboard.content.contains(CF_DIBV5));
   EXPECT_TRUE(m_clipboard.content.contains(CF_DIB));
}

TEST_F(ImageClipboardTest, TheModernHeaderDescribesABottomUpImageWithAlpha)
{
   ASSERT_TRUE(copy({Bytes(3 * 2 * 4), 3, 2, 12}));
   const auto v5 = header<BITMAPV5HEADER>(CF_DIBV5);

   EXPECT_EQ(sizeof(BITMAPV5HEADER), v5.bV5Size);
   EXPECT_EQ(3, v5.bV5Width);
   EXPECT_EQ(2, v5.bV5Height);
   EXPECT_EQ(static_cast<DWORD>(BI_BITFIELDS), v5.bV5Compression);
   EXPECT_EQ(0xFF000000u, v5.bV5AlphaMask);
   EXPECT_EQ(24u, v5.bV5SizeImage);
}

TEST_F(ImageClipboardTest, TheClassicHeaderDescribesA32BitImage)
{
   ASSERT_TRUE(copy({Bytes(3 * 2 * 4), 3, 2, 12}));
   const auto classic = header<BITMAPINFOHEADER>(CF_DIB);

   EXPECT_EQ(sizeof(BITMAPINFOHEADER), classic.biSize);
   EXPECT_EQ(32, classic.biBitCount);
   EXPECT_EQ(static_cast<DWORD>(BI_RGB), classic.biCompression);
}

// A DIB stores its rows bottom-up while the decoded image is top-down.
TEST_F(ImageClipboardTest, FlipsTheRows)
{
   ASSERT_TRUE(copy({bytesOf({1, 1, 1, 255, 2, 2, 2, 255}), 1, 2, 4}));

   EXPECT_EQ(bytesOf({2, 2, 2, 255, 1, 1, 1, 255}), pixels(CF_DIB, sizeof(BITMAPINFOHEADER)));
   EXPECT_EQ(bytesOf({2, 2, 2, 255, 1, 1, 1, 255}), pixels(CF_DIBV5, sizeof(BITMAPV5HEADER)));
}

TEST_F(ImageClipboardTest, DropsStridePadding)
{
   ASSERT_TRUE(copy({bytesOf({1, 1, 1, 255, 9, 9, 9, 9, 2, 2, 2, 255, 9, 9, 9, 9}), 1, 2, 8}));

   EXPECT_EQ(bytesOf({2, 2, 2, 255, 1, 1, 1, 255}), pixels(CF_DIB, sizeof(BITMAPINFOHEADER)));
}

struct AlphaCase
{
   std::vector<int> premultiplied;
   std::vector<int> straight;
};

class StraightAlphaTest : public ImageClipboardTest, public testing::WithParamInterface<AlphaCase> {};

TEST_P(StraightAlphaTest, UndoesThePremultiplication)
{
   ASSERT_TRUE(copy({bytesOf(GetParam().premultiplied), 1, 1, 4}));

   EXPECT_EQ(bytesOf(GetParam().straight), pixels(CF_DIBV5, sizeof(BITMAPV5HEADER)));
}

// Opaque and fully transparent pixels stay as they are (no division by zero); a channel above
// its alpha, which valid premultiplied data never has, saturates instead of wrapping around.
INSTANTIATE_TEST_CASE_P(Pixels, StraightAlphaTest, testing::Values(
   AlphaCase {{10, 20, 30, 255}, {10, 20, 30, 255}},
   AlphaCase {{10, 20, 30, 0}, {10, 20, 30, 0}},
   AlphaCase {{64, 32, 0, 128}, {127, 63, 0, 128}},
   AlphaCase {{1, 1, 1, 1}, {255, 255, 255, 1}},
   AlphaCase {{200, 100, 50, 100}, {255, 255, 127, 100}},
   AlphaCase {{254, 127, 0, 254}, {255, 127, 0, 254}}), );

// ---------------------------------------------------------------------------------------
// Failure paths
// ---------------------------------------------------------------------------------------

TEST_F(ImageClipboardTest, RetriesWhileAnotherProcessHoldsTheClipboard)
{
   m_clipboard.busyAttempts = 4;

   EXPECT_TRUE(copy({Bytes(4), 1, 1, 4}));
   EXPECT_EQ((Log {"wait", "wait", "wait", "wait", "open", "empty", "close"}), m_clipboard.log);
}

TEST_F(ImageClipboardTest, GivesUpAfterFiveAttempts)
{
   m_clipboard.busyAttempts = 100;

   EXPECT_FALSE(copy({Bytes(4), 1, 1, 4}));
   EXPECT_EQ(95, m_clipboard.busyAttempts);
   EXPECT_TRUE(m_clipboard.content.empty());
}

// One published format is enough for a paste to work.
TEST_F(ImageClipboardTest, OneRefusedFormatIsStillASuccess)
{
   for (const UINT refused : {UINT {CF_DIBV5}, UINT {CF_DIB}}) {
      m_clipboard.refusedFormats = {refused};
      EXPECT_TRUE(copy({Bytes(4), 1, 1, 4}));
      EXPECT_EQ(1u, m_clipboard.content.size());
   }
}

TEST_F(ImageClipboardTest, FailsWhenEverythingIsRefusedButStillCloses)
{
   m_clipboard.refusedFormats = {CF_DIBV5, CF_DIB};

   EXPECT_FALSE(copy({Bytes(4), 1, 1, 4}));
   EXPECT_EQ("close", m_clipboard.log.back());
}

TEST_F(ImageClipboardTest, FailsCleanlyWithoutMemory)
{
   m_clipboard.allocationFails = true;

   EXPECT_FALSE(copy({Bytes(4), 1, 1, 4}));
   EXPECT_EQ("close", m_clipboard.log.back());
}
