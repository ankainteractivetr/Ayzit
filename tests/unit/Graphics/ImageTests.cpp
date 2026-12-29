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

#include "framework/Graphics/Image/ImageInfoText.hpp"
#include "framework/Graphics/Image/OFreeImageDecoder.hpp"
#include "framework/Graphics/Image/OFreeImageEncoder.hpp"
#include "framework/Graphics/Image/OImageFileReader.hpp"
#include "framework/Graphics/Image/OImageMetadataReader.hpp"
#include "framework/Graphics/Image/OWicImageDecoder.hpp"
#include "framework/Graphics/Image/OWicImageThumbnailer.hpp"
#include "support/GifBuilder.hpp"
#include "support/ModelFiles.hpp"
#include "support/ObjectContract.hpp"
#include "support/Pixels.hpp"
#include "support/TemporaryDirectory.hpp"

#include <cstring>

using namespace anka::Graphics::Image;
using namespace ayzit::Tests;
using namespace std::chrono_literals;

namespace
{
   // A Targa file, which only FreeImage reads.
   std::string solidTga(std::uint8_t width, std::uint8_t height, Pixel color)
   {
      std::string bytes {std::string {"\0\0\2\0\0\0\0\0\0\0\0\0", 12} + static_cast<char>(width) + '\0' + static_cast<char>(height) + '\0' + "\x20\x28"};
      for (int i {0}; i < width * height; ++i)
         bytes.append(reinterpret_cast<const char*>(&color), 4);
      return bytes;
   }

   std::string solidBmpFile(std::uint32_t width, std::uint32_t height) { return ModelFiles::solidBmp(width, height, 255, 0, 0); }
}

// ---------------------------------------------------------------------------------------
// Info text
// ---------------------------------------------------------------------------------------

namespace
{
   struct SizeCase
   {
      std::uint64_t bytes;
      const wchar_t* text;
   };

   ImageMetadata sized(std::uint32_t width, std::uint32_t height)
   {
      ImageMetadata meta;
      meta.width  = width;
      meta.height = height;
      return meta;
   }
}

TEST(ImageInfoTextTest, FileSizesScaleToAReadableUnit)
{
   for (const auto& [bytes, text] : {SizeCase {0, L"\u2014"}, SizeCase {1, L"1 B"}, SizeCase {1'023, L"1023 B"}, SizeCase {1'024, L"1.0 KB"}, SizeCase {1'536, L"1.5 KB"},
                                     SizeCase {1'048'576, L"1.0 MB"}, SizeCase {1'073'741'824, L"1.0 GB"}, SizeCase {5'497'558'138'880, L"5120.0 GB"}})
      EXPECT_EQ(text, ImageInfoText::fileSize(bytes));
}

// The unit has to be chosen after rounding: 1048524 bytes are 1023.95 KB.
TEST(ImageInfoTextTest, RoundingNeverShows1024OfAUnit)
{
   for (const auto& [bytes, text] : {SizeCase {1'023, L"1023 B"}, SizeCase {1'048'500, L"1023.9 KB"}, SizeCase {1'048'525, L"1.0 MB"},
                                     SizeCase {1'048'575, L"1.0 MB"}, SizeCase {1'073'741'823, L"1.0 GB"}})
      EXPECT_EQ(text, ImageInfoText::fileSize(bytes));
}

TEST(ImageInfoTextTest, KilobytesRoundUpLikeExplorer)
{
   for (const auto& [bytes, text] : {SizeCase {0, L"\u2014"}, SizeCase {1, L"1 KB"}, SizeCase {1'024, L"1 KB"}, SizeCase {1'025, L"2 KB"}, SizeCase {1'048'576, L"1024 KB"}})
      EXPECT_EQ(text, ImageInfoText::kilobytes(bytes));
}

TEST(ImageInfoTextTest, KilobytesOfTheLargestSizeDoNotWrap)
{
   EXPECT_EQ(L"18014398509481984 KB", ImageInfoText::kilobytes(UINT64_MAX));
   EXPECT_EQ(L"18014398509481983 KB", ImageInfoText::kilobytes(UINT64_MAX - 1'023));
}

TEST(ImageInfoTextTest, DimensionsAndAspectRatio)
{
   EXPECT_EQ(L"1920 \u00D7 1080", ImageInfoText::dimensions(sized(1920, 1080)));
   EXPECT_EQ(L"1920 \u00D7 1080 px", ImageInfoText::pixelDimensions(sized(1920, 1080)));
   EXPECT_EQ(L"16:9", ImageInfoText::aspectRatio(sized(1920, 1080)));
   EXPECT_EQ(L"1:1", ImageInfoText::aspectRatio(sized(7, 7)));
   EXPECT_EQ(L"1:4000", ImageInfoText::aspectRatio(sized(1, 4000)));
}

TEST(ImageInfoTextTest, UnknownFactsShowADash)
{
   for (const ImageMetadata& meta : {ImageMetadata {}, sized(0, 5), sized(5, 0)}) {
      EXPECT_EQ(L"\u2014", ImageInfoText::dimensions(meta));
      EXPECT_EQ(L"\u2014", ImageInfoText::pixelDimensions(meta));
      EXPECT_EQ(L"\u2014", ImageInfoText::aspectRatio(meta));
      EXPECT_EQ(L"\u2014", ImageInfoText::colorDepth(meta));
      EXPECT_EQ(L"\u2014", ImageInfoText::resolution(meta));
   }
   EXPECT_EQ(L"\u2014", ImageInfoText::orDash(L""));
   EXPECT_EQ(L" ", ImageInfoText::orDash(L" "));
}

TEST(ImageInfoTextTest, DepthAndResolution)
{
   ImageMetadata meta;
   meta.bitDepth    = 32;
   meta.pixelFormat = L"RGBA";
   meta.dpiX        = 95.9866;
   meta.dpiY        = 300.0;

   EXPECT_EQ(L"32-bit RGBA", ImageInfoText::colorDepth(meta));
   EXPECT_EQ(L"96 \u00D7 300 DPI", ImageInfoText::resolution(meta));
   meta.dpiY = 0.0;
   EXPECT_EQ(L"\u2014", ImageInfoText::resolution(meta));
}

// ---------------------------------------------------------------------------------------
// Value types
// ---------------------------------------------------------------------------------------

TEST(ImageSequenceTest, StartsEmptyAndLoopsForever)
{
   const ImageSequence sequence;

   EXPECT_TRUE(sequence.empty());
   EXPECT_FALSE(sequence.isAnimated());
   EXPECT_EQ(ImageSequence::k_loopForever, sequence.loopCount());
   EXPECT_THROW(sequence.frame(0), std::out_of_range);
}

TEST(ImageSequenceTest, TwoFramesMakeAnAnimation)
{
   ImageSequence sequence;
   sequence.addFrame({solidImage(2, 2, k_redPixel), 50ms});
   EXPECT_FALSE(sequence.isAnimated());
   sequence.addFrame({solidImage(2, 2, k_bluePixel), 70ms});
   sequence.setLoopCount(3);

   EXPECT_TRUE(sequence.isAnimated());
   EXPECT_EQ(70ms, sequence.frame(1).delay());
   EXPECT_EQ(k_bluePixel, pixelAt(sequence.frame(1).image(), 1, 1));
   EXPECT_EQ(3u, sequence.loopCount());
}

TEST(DecodedImageTest, DefaultsToNothing)
{
   EXPECT_TRUE(DecodedImage {}.empty());
   EXPECT_TRUE(ImageFrame {}.empty());
   EXPECT_EQ(0u, DecodedImage {}.width());
}

// ---------------------------------------------------------------------------------------
// Decoding files
// ---------------------------------------------------------------------------------------

namespace
{
   class ImageFileTest : public testing::Test
   {
      protected:
         ImageSequence readGif(const GifBuilder& gif) const { return m_reader.readSequence(m_directory.write(L"a.gif", gif.build())); }

         // Encodes with production's writer and gives the path back.
         std::wstring encode(const wchar_t* name, const DecodedImage& image) const
         {
            const std::wstring path {m_directory.file(name)};
            EXPECT_TRUE(OFreeImageEncoder {}.encode(image, path)) << name;
            return path;
         }

         TemporaryDirectory      m_directory;
         const OImageFileReader& m_reader {OImageFileReader::getInstance()};
   };
}

TEST_F(ImageFileTest, SingletonsHonourTheObjectContract)
{
   expectObjectContract(OImageFileReader::getInstance());
   expectObjectContract(OImageMetadataReader::getInstance());
   expectObjectContract(OWicImageThumbnailer::getInstance());
}

TEST_F(ImageFileTest, ReadsAStillImage)
{
   const ImageSequence sequence {m_reader.readSequence(m_directory.write(L"a.bmp", solidBmpFile(3, 2)))};

   ASSERT_EQ(1u, sequence.frameCount());
   const DecodedImage& image {sequence.frame(0).image()};
   EXPECT_EQ(3u, image.width());
   EXPECT_EQ(2u, image.height());
   EXPECT_EQ(12u, image.stride());
   EXPECT_EQ(k_redPixel, pixelAt(image, 2, 1));
}

TEST_F(ImageFileTest, UnreadableFilesGiveNothing)
{
   for (const std::wstring& path : {std::wstring {}, m_directory.file(L"missing.png"), m_directory.path().wstring(), m_directory.write(L"empty.png", ""),
                                    m_directory.write(L"text.png", "not an image"), m_directory.write(L"cut.png", "\x89PNG\r\n\x1a\n")}) {
      EXPECT_TRUE(m_reader.readSequence(path).empty());
      EXPECT_TRUE(m_reader.read(path).empty());
   }
}

TEST_F(ImageFileTest, TheContentDecidesNotTheExtension)
{
   EXPECT_EQ(5u, m_reader.read(m_directory.write(L"really_a_bmp.jpg", solidBmpFile(5, 1))).width());
}

// Formats Windows does not know go to the second decoder, still top row first.
TEST_F(ImageFileTest, FallsBackToFreeImage)
{
   const std::wstring path {m_directory.write(L"a.tga", solidTga(3, 2, k_greenPixel))};
   ImageSequence sequence;
   EXPECT_FALSE(OWicImageDecoder {}.decode(path, sequence));
   EXPECT_EQ(k_greenPixel, pixelAt(m_reader.read(path), 0, 0));
}

TEST_F(ImageFileTest, AlphaIsPremultiplied)
{
   const Pixel        half {200, 100, 50, 128};
   const std::wstring tga {m_directory.write(L"a.tga", solidTga(2, 2, half))};
   const Pixel        result {pixelAt(m_reader.read(tga), 0, 0)};

   EXPECT_NEAR(100, result.blue, 1);
   EXPECT_NEAR(50, result.green, 1);
   EXPECT_NEAR(25, result.red, 1);
   EXPECT_EQ(128, result.alpha);
}

TEST_F(ImageFileTest, BothDecodersAgree)
{
   const std::wstring path {encode(L"a.png", solidImage(9, 5, {60, 40, 20, 128}))};
   ImageSequence wic;
   ImageSequence freeImage;
   ASSERT_TRUE(OWicImageDecoder {}.decode(path, wic));
   ASSERT_TRUE(OFreeImageDecoder {}.decode(path, freeImage));
   const Pixel a {pixelAt(wic.frame(0).image(), 8, 4)};
   const Pixel b {pixelAt(freeImage.frame(0).image(), 8, 4)};

   EXPECT_NEAR(a.blue, b.blue, 1);
   EXPECT_NEAR(a.red, b.red, 1);
   EXPECT_EQ(a.alpha, b.alpha);
}

TEST_F(ImageFileTest, ReadsFromMemory)
{
   for (const std::string& bytes : {solidBmpFile(4, 3), solidTga(4, 3, k_redPixel)}) {
      const DecodedImage image {m_reader.readMemory(reinterpret_cast<const std::byte*>(bytes.data()), bytes.size())};
      ASSERT_EQ(4u, image.width());
      EXPECT_EQ(k_redPixel, pixelAt(image, 3, 2));
   }
}

TEST_F(ImageFileTest, BadMemoryGivesNothing)
{
   const std::byte junk[32] {};

   EXPECT_TRUE(m_reader.readMemory(nullptr, 100).empty());
   EXPECT_TRUE(m_reader.readMemory(junk, 0).empty());
   EXPECT_TRUE(m_reader.readMemory(junk, sizeof(junk)).empty());
}

// ---------------------------------------------------------------------------------------
// Animated GIF
// ---------------------------------------------------------------------------------------

TEST_F(ImageFileTest, GifTimingAndLoopsAreRead)
{
   const ImageSequence sequence {readGif(GifBuilder {4, 4}.loops(7).frame({.width = 4, .height = 4, .delay = 5}).frame({.width = 4, .height = 4, .delay = 0}))};

   ASSERT_EQ(2u, sequence.frameCount());
   EXPECT_EQ(50ms, sequence.frame(0).delay());
   EXPECT_EQ(100ms, sequence.frame(1).delay());   // browsers replace a zero delay the same way
   EXPECT_EQ(7u, sequence.loopCount());
}

TEST_F(ImageFileTest, AGifWithoutLoopBlockOrWithZeroLoopsForever)
{
   const GifFrame frame {.width = 2, .height = 2};
   EXPECT_EQ(ImageSequence::k_loopForever, readGif(GifBuilder {2, 2}.frame(frame).frame(frame)).loopCount());
   EXPECT_EQ(ImageSequence::k_loopForever, readGif(GifBuilder {2, 2}.loops(0).frame(frame).frame(frame)).loopCount());
}

TEST_F(ImageFileTest, ASingleFrameGifIsAStill)
{
   const ImageSequence sequence {readGif(GifBuilder {2, 2}.loops(3).frame({.width = 2, .height = 2, .delay = 50}))};

   EXPECT_FALSE(sequence.isAnimated());
   EXPECT_EQ(0ms, sequence.frame(0).delay());
}

TEST_F(ImageFileTest, PartialFramesAreDrawnOverThePreviousOnes)
{
   const ImageSequence sequence {readGif(GifBuilder {4, 2}.frame({.width = 4, .height = 2, .disposal = 1}).frame({.left = 2, .top = 1, .width = 2, .height = 1, .color = GifColor::Blue}))};
   const DecodedImage& second {sequence.frame(1).image()};

   EXPECT_EQ(4u, second.width());
   EXPECT_EQ(k_redPixel, pixelAt(second, 0, 0));
   EXPECT_EQ(k_redPixel, pixelAt(second, 1, 1));
   EXPECT_EQ(k_bluePixel, pixelAt(second, 2, 1));
}

TEST_F(ImageFileTest, TransparentPixelsLetThePreviousFrameThrough)
{
   const ImageSequence sequence {readGif(GifBuilder {4, 1}.frame({.width = 4, .disposal = 1}).frame({.width = 4, .color = GifColor::Green, .transparentColumns = 2}))};

   EXPECT_EQ(k_redPixel, pixelAt(sequence.frame(1).image(), 1, 0));
   EXPECT_EQ(k_greenPixel, pixelAt(sequence.frame(1).image(), 2, 0));
}

namespace
{
   struct DisposalCase
   {
      std::uint8_t disposal;
      Pixel        covered;   // where the disposed middle frame had been
   };
}

class GifDisposalTest : public ImageFileTest, public testing::WithParamInterface<DisposalCase> {};

// Red canvas, blue square that is disposed, then a green dot elsewhere.
TEST_P(GifDisposalTest, CleansUpAsTheFileAsks)
{
   const ImageSequence sequence {readGif(GifBuilder {4, 1}
      .frame({.width = 4, .disposal = 1})
      .frame({.left = 1, .width = 1, .color = GifColor::Blue, .disposal = GetParam().disposal})
      .frame({.left = 3, .width = 1, .color = GifColor::Green}))};
   ASSERT_EQ(3u, sequence.frameCount());

   EXPECT_EQ(k_bluePixel, pixelAt(sequence.frame(1).image(), 1, 0));
   EXPECT_EQ(GetParam().covered, pixelAt(sequence.frame(2).image(), 1, 0));
   EXPECT_EQ(k_redPixel, pixelAt(sequence.frame(2).image(), 0, 0));
   EXPECT_EQ(k_greenPixel, pixelAt(sequence.frame(2).image(), 3, 0));
}

INSTANTIATE_TEST_CASE_P(Modes, GifDisposalTest, testing::Values(
   DisposalCase {0, k_bluePixel}, DisposalCase {1, k_bluePixel}, DisposalCase {2, k_clearPixel}, DisposalCase {3, k_redPixel}), );

// Broken files place frames partly or fully outside the canvas; nothing may be written there.
TEST_F(ImageFileTest, FramesOutsideTheCanvasAreClipped)
{
   const ImageSequence sequence {readGif(GifBuilder {4, 4}.frame({.width = 4, .height = 4, .disposal = 1})
      .frame({.left = 3, .top = 3, .width = 9, .height = 9, .color = GifColor::Blue, .disposal = 2}).frame({.left = 900, .top = 900, .width = 2, .height = 2}))};
   ASSERT_EQ(3u, sequence.frameCount());

   EXPECT_EQ(4u, sequence.frame(1).image().width());
   EXPECT_EQ(k_bluePixel, pixelAt(sequence.frame(1).image(), 3, 3));
   EXPECT_EQ(k_clearPixel, pixelAt(sequence.frame(2).image(), 3, 3));
   EXPECT_EQ(k_redPixel, pixelAt(sequence.frame(2).image(), 2, 2));
}

// ---------------------------------------------------------------------------------------
// Encoding
// ---------------------------------------------------------------------------------------

class EncodeTest : public ImageFileTest, public testing::WithParamInterface<const wchar_t*> {};

TEST_P(EncodeTest, WritesAReadableFile)
{
   const DecodedImage image {m_reader.read(encode(GetParam(), solidImage(16, 8, k_redPixel)))};
   ASSERT_EQ(16u, image.width());
   ASSERT_EQ(8u, image.height());

   EXPECT_EQ(k_redPixel, pixelAt(image, 7, 3));
}

INSTANTIATE_TEST_CASE_P(Formats, EncodeTest, testing::Values(L"a.png", L"a.bmp", L"a.tif", L"a.tga", L"a.gif", L"A.PNG"), );

// FreeImage reports 32-bit support for JPEG but means CMYK, so alpha must go before saving.
TEST_F(ImageFileTest, JpegCanBeWritten)
{
   for (const wchar_t* name : {L"a.jpg", L"b.JPEG"}) {
      const Pixel back {pixelAt(m_reader.read(encode(name, solidImage(16, 8, k_redPixel))), 8, 4)};
      EXPECT_NEAR(255, back.red, 5);   // JPEG is lossy
      EXPECT_NEAR(0, back.green, 5);
      EXPECT_EQ(255, back.alpha);
   }
}

TEST_F(ImageFileTest, TransparencySurvivesPng)
{
   const Pixel half {60, 40, 20, 128};
   const Pixel back {pixelAt(m_reader.read(encode(L"a.png", solidImage(4, 4, half))), 0, 0)};

   EXPECT_NEAR(half.blue, back.blue, 1);
   EXPECT_NEAR(half.red, back.red, 1);
   EXPECT_EQ(half.alpha, back.alpha);
}

TEST_F(ImageFileTest, RowsKeepTheirOrderAndPaddingIsSkipped)
{
   std::vector<std::byte> pixels(2 * 16, std::byte {0xCD});
   const Pixel rows[2] {k_redPixel, k_bluePixel};
   std::memcpy(pixels.data(), &rows[0], 4);
   std::memcpy(pixels.data() + 16, &rows[1], 4);
   const DecodedImage image {m_reader.read(encode(L"a.png", {pixels, 1, 2, 16}))};

   EXPECT_EQ(k_redPixel, pixelAt(image, 0, 0));
   EXPECT_EQ(k_bluePixel, pixelAt(image, 0, 1));
}

TEST_F(ImageFileTest, ImpossibleEncodesFail)
{
   const OFreeImageEncoder encoder;

   EXPECT_FALSE(encoder.encode({}, m_directory.file(L"a.png")));
   EXPECT_FALSE(encoder.encode(solidImage(1, 1, k_redPixel), m_directory.file(L"a.unknown")));
   EXPECT_FALSE(encoder.encode(solidImage(1, 1, k_redPixel), m_directory.file(L"noextension")));
   EXPECT_FALSE(encoder.encode(solidImage(1, 1, k_redPixel), m_directory.file(L"no\\folder\\a.png")));
   EXPECT_FALSE(std::filesystem::exists(m_directory.file(L"a.unknown")));
}

TEST_F(ImageFileTest, FormatKeysJoinEquivalentExtensions)
{
   const OFreeImageEncoder encoder;

   EXPECT_FALSE(encoder.encodableFormatKey(L".png").empty());
   EXPECT_EQ(encoder.encodableFormatKey(L".jpg"), encoder.encodableFormatKey(L".jpeg"));
   EXPECT_EQ(encoder.encodableFormatKey(L"png"), encoder.encodableFormatKey(L".PNG"));
   EXPECT_NE(encoder.encodableFormatKey(L".png"), encoder.encodableFormatKey(L".bmp"));
   for (const wchar_t* extension : {L"", L".", L".xyz", L".svg", L".obj"})
      EXPECT_EQ(L"", encoder.encodableFormatKey(extension)) << extension;
}

// ---------------------------------------------------------------------------------------
// Metadata
// ---------------------------------------------------------------------------------------

TEST_F(ImageFileTest, MetadataDescribesTheFile)
{
   const std::wstring  path {encode(L"photo.one.png", solidImage(30, 20, {0, 0, 128, 128}))};
   const ImageMetadata meta {OImageMetadataReader::getInstance().read(path)};

   EXPECT_EQ(L"photo.one.png", meta.fileName);
   EXPECT_EQ(path, meta.filePath);
   EXPECT_EQ(L"PNG", meta.format);
   EXPECT_EQ(std::filesystem::file_size(path), meta.fileSizeBytes);
}

TEST_F(ImageFileTest, MetadataDescribesThePixels)
{
   const std::wstring  path {encode(L"photo.png", solidImage(30, 20, {0, 0, 128, 128}))};
   const ImageMetadata meta {OImageMetadataReader::getInstance().read(path)};

   EXPECT_EQ(30u, meta.width);
   EXPECT_EQ(20u, meta.height);
   EXPECT_EQ(32u, meta.bitDepth);
   EXPECT_EQ(4u, meta.channelCount);
   EXPECT_EQ(L"RGBA", meta.pixelFormat);
   EXPECT_EQ(1u, meta.frameCount);
}

TEST_F(ImageFileTest, MetadataNamesTheContainer)
{
   const OImageMetadataReader& reader {OImageMetadataReader::getInstance()};

   EXPECT_EQ(L"BMP", reader.read(m_directory.write(L"a.jpg", solidBmpFile(2, 2))).format);
   EXPECT_EQ(L"PNG", reader.read(encode(L"b.png", solidImage(8, 8, k_redPixel))).format);
   EXPECT_EQ(L"TIFF", reader.read(encode(L"b.tif", solidImage(8, 8, k_redPixel))).format);
}

TEST_F(ImageFileTest, MetadataCountsGifFrames)
{
   const GifFrame      frame {.width = 2, .height = 2};
   const ImageMetadata meta {OImageMetadataReader::getInstance().read(m_directory.write(L"a.gif", GifBuilder {2, 2}.frame(frame).frame(frame).frame(frame).build()))};

   EXPECT_EQ(L"GIF", meta.format);
   EXPECT_EQ(3u, meta.frameCount);
}

// Models and damaged images still have a name, a size and a date.
TEST_F(ImageFileTest, FileFactsAreReadEvenIfTheImageIsNot)
{
   const std::wstring  path {m_directory.write(L"model.obj", "12345")};
   const ImageMetadata meta {OImageMetadataReader::getInstance().read(path)};
   const auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();

   EXPECT_FALSE(meta.valid());
   EXPECT_EQ(5u, meta.fileSizeBytes);
   EXPECT_LT(std::abs(now - meta.modifiedUnixUtc), 60);
   ASSERT_EQ(16u, meta.modified.size());   // "2026-01-31 12:59"
   EXPECT_EQ(L'-', meta.modified[4]);
   EXPECT_EQ(L':', meta.modified[13]);
}

TEST_F(ImageFileTest, MissingFilesKeepOnlyTheirName)
{
   for (const auto& [path, name] : {std::pair {L"Q:\\no\\a.png", L"a.png"}, std::pair {L"Q:/no/b.png", L"b.png"}, std::pair {L"c.none", L"c.none"}, std::pair {L"", L""}}) {
      const ImageMetadata meta {OImageMetadataReader::getInstance().read(path)};
      EXPECT_EQ(name, meta.fileName);
      EXPECT_EQ(0u, meta.fileSizeBytes);
      EXPECT_EQ(L"", meta.created);
      EXPECT_FALSE(meta.valid());
   }
}

// ---------------------------------------------------------------------------------------
// Thumbnails
// ---------------------------------------------------------------------------------------

namespace
{
   struct ThumbCase
   {
      std::uint32_t width;
      std::uint32_t height;
      std::uint32_t edge;
      std::uint32_t thumbWidth;
      std::uint32_t thumbHeight;
   };
}

class ThumbnailTest : public ImageFileTest, public testing::WithParamInterface<ThumbCase> {};

TEST_P(ThumbnailTest, FitsTheLongerEdge)
{
   const auto [width, height, edge, thumbWidth, thumbHeight] = GetParam();
   const DecodedImage thumb {OWicImageThumbnailer::getInstance().thumbnail(m_directory.write(L"a.bmp", solidBmpFile(width, height)), edge)};

   EXPECT_EQ(thumbWidth, thumb.width());
   EXPECT_EQ(thumbHeight, thumb.height());
   EXPECT_EQ(k_redPixel, pixelAt(thumb, 0, 0));
}

// The last three: never enlarged, exactly fitting, and a thin line that must not vanish.
INSTANTIATE_TEST_CASE_P(Sizes, ThumbnailTest, testing::Values(
   ThumbCase {200, 100, 50, 50, 25}, ThumbCase {100, 200, 50, 25, 50}, ThumbCase {90, 90, 32, 32, 32},
   ThumbCase {10, 5, 100, 10, 5}, ThumbCase {64, 32, 64, 64, 32}, ThumbCase {1000, 1, 100, 100, 1}), );

TEST_F(ImageFileTest, ThumbnailsFallBackToTheFullDecoder)
{
   const OWicImageThumbnailer& thumbnailer {OWicImageThumbnailer::getInstance()};

   EXPECT_EQ(k_greenPixel, pixelAt(thumbnailer.thumbnail(m_directory.write(L"a.tga", solidTga(4, 4, k_greenPixel)), 64), 0, 0));
   EXPECT_TRUE(thumbnailer.thumbnail(m_directory.file(L"missing.png"), 64).empty());
}
