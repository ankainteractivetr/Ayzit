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

#include "framework/Core/IO/File/OFile.hpp"
#include "framework/Core/IO/File/OIniFile.hpp"
#include "framework/Core/IO/File/OTextFile.hpp"
#include "support/ObjectContract.hpp"
#include "support/TemporaryDirectory.hpp"

#include <numeric>

using namespace anka::Core::File;
using ayzit::Tests::readBytes;
using ayzit::Tests::TemporaryDirectory;
namespace fs = std::filesystem;

// The IFile contract is provided by three classes (OFile, OTextFile, OIniFile); the common
// behaviour is written once and applied to all, so a change breaking one shows up at once.

namespace
{
   using Bytes = std::vector<unsigned char>;

   Bytes toBytes(std::string_view text) { return {text.begin(), text.end()}; }

   bool writeText(IFile& file, std::string_view text) { return file.write(text.data(), text.size()); }

   template <typename T>
   class FileContract : public testing::Test
   {
      protected:
         TemporaryDirectory m_directory;
         T                  m_file {L"nesne", L"veri.bin", m_directory.path()};
   };

   using FileTypes = testing::Types<OFile, OTextFile, OIniFile>;
   TYPED_TEST_CASE(FileContract, FileTypes);
}

// ---------------------------------------------------------------------------------------
// Properties
// ---------------------------------------------------------------------------------------

TYPED_TEST(FileContract, KeepsConstructorArguments)
{
   EXPECT_EQ(L"nesne", this->m_file.getName());
   EXPECT_EQ(L"veri.bin", this->m_file.getFileName());
   EXPECT_EQ(this->m_directory.path().wstring(), this->m_file.getFilePath().wstring());
}

TYPED_TEST(FileContract, DefaultConstructedIsClosedAndNameless)
{
   const TypeParam file;

   EXPECT_FALSE(file.isOpen());
   EXPECT_TRUE(file.getFileName().empty());
   EXPECT_TRUE(file.getFilePath().empty());
}

TYPED_TEST(FileContract, HonoursTheObjectContract)
{
   ayzit::Tests::expectObjectContract(this->m_file);
}

// Construction does not touch the disk: the file is born with open().
TYPED_TEST(FileContract, ConstructionTouchesNothingOnDisk)
{
   EXPECT_FALSE(this->m_file.isOpen());
   EXPECT_FALSE(fs::exists(this->m_directory.file(L"veri.bin")));
}

// ---------------------------------------------------------------------------------------
// Open / close
// ---------------------------------------------------------------------------------------

TYPED_TEST(FileContract, OpenCreatesAMissingFile)
{
   ASSERT_TRUE(this->m_file.open());

   EXPECT_TRUE(this->m_file.isOpen());
   EXPECT_TRUE(fs::exists(this->m_directory.file(L"veri.bin")));
}

TYPED_TEST(FileContract, OpenCreatesMissingFoldersRecursively)
{
   this->m_file.setFilePath(this->m_directory.path() / L"a" / L"b c" / L"\u015F\u0131\u011F");

   ASSERT_TRUE(this->m_file.open());
   EXPECT_TRUE(fs::exists(this->m_file.getFilePath() / L"veri.bin"));
}

TYPED_TEST(FileContract, OpeningTwiceKeepsTheSameSession)
{
   ASSERT_TRUE(this->m_file.open());
   ASSERT_TRUE(writeText(this->m_file, "bir"));

   EXPECT_TRUE(this->m_file.open());
   EXPECT_EQ(toBytes("bir"), this->m_file.readAll());
}

TYPED_TEST(FileContract, CloseIsIdempotent)
{
   EXPECT_TRUE(this->m_file.close());

   ASSERT_TRUE(this->m_file.open());
   EXPECT_TRUE(this->m_file.close());
   EXPECT_TRUE(this->m_file.close());
   EXPECT_FALSE(this->m_file.isOpen());
}

TYPED_TEST(FileContract, OpenFailsWhenTheNameIsAFolder)
{
   fs::create_directories(this->m_directory.path() / L"veri.bin");

   EXPECT_FALSE(this->m_file.open());
   EXPECT_FALSE(this->m_file.isOpen());
}

TYPED_TEST(FileContract, OpenFailsForAnInvalidFileName)
{
   this->m_file.setFileName(L"gecersiz<>|?.bin");

   EXPECT_FALSE(this->m_file.open());
}

TYPED_TEST(FileContract, OpenFailsForAReadOnlyFile)
{
   const std::wstring path {this->m_directory.write(L"veri.bin", "x")};
   fs::permissions(path, fs::perms::owner_read, fs::perm_options::replace);

   EXPECT_FALSE(this->m_file.open());

   fs::permissions(path, fs::perms::owner_all, fs::perm_options::replace);   // so the folder can be removed
}

// The destructor must close the file; Windows would refuse to delete it otherwise.
TYPED_TEST(FileContract, DestructionReleasesTheHandle)
{
   const std::wstring path {this->m_directory.file(L"gecici.bin")};
   {
      TypeParam file {L"x", L"gecici.bin", this->m_directory.path()};
      ASSERT_TRUE(file.open());
   }

   EXPECT_TRUE(fs::remove(path));
}

// ---------------------------------------------------------------------------------------
// Write / read
// ---------------------------------------------------------------------------------------

TYPED_TEST(FileContract, ClosedFileRefusesEveryOperation)
{
   EXPECT_FALSE(writeText(this->m_file, "x"));
   EXPECT_FALSE(this->m_file.truncate());
   EXPECT_TRUE(this->m_file.readAll().empty());
}

TYPED_TEST(FileContract, ReadsBackWhatWasWritten)
{
   ASSERT_TRUE(this->m_file.open());
   ASSERT_TRUE(writeText(this->m_file, "merhaba"));

   EXPECT_EQ(toBytes("merhaba"), this->m_file.readAll());
}

// Binary mode: 0x00, 0x1A (the old end-of-file mark) and CR/LF bytes must stay as they are.
TYPED_TEST(FileContract, PreservesEveryByteValue)
{
   Bytes all(256);
   std::iota(all.begin(), all.end(), static_cast<unsigned char>(0));

   ASSERT_TRUE(this->m_file.open());
   ASSERT_TRUE(this->m_file.write(all.data(), all.size()));
   EXPECT_EQ(all, this->m_file.readAll());
}

TYPED_TEST(FileContract, ZeroSizedWriteSucceedsAndAddsNothing)
{
   ASSERT_TRUE(this->m_file.open());

   EXPECT_TRUE(this->m_file.write("", 0));
   EXPECT_TRUE(this->m_file.readAll().empty());
}

TYPED_TEST(FileContract, SuccessiveWritesAppend)
{
   ASSERT_TRUE(this->m_file.open());
   ASSERT_TRUE(writeText(this->m_file, "bir "));
   ASSERT_TRUE(writeText(this->m_file, "iki"));

   EXPECT_EQ(toBytes("bir iki"), this->m_file.readAll());
}

// Reading moves the stream position: a write that follows a read must still go to the end.
TYPED_TEST(FileContract, WritingAfterReadingStillAppends)
{
   ASSERT_TRUE(this->m_file.open());
   ASSERT_TRUE(writeText(this->m_file, "bir"));
   ASSERT_EQ(toBytes("bir"), this->m_file.readAll());

   ASSERT_TRUE(writeText(this->m_file, "iki"));
   EXPECT_EQ(toBytes("biriki"), this->m_file.readAll());
}

TYPED_TEST(FileContract, ReadingTwiceGivesTheSameBytes)
{
   ASSERT_TRUE(this->m_file.open());
   ASSERT_TRUE(writeText(this->m_file, "tekrar"));

   EXPECT_EQ(this->m_file.readAll(), this->m_file.readAll());
}

TYPED_TEST(FileContract, ReopeningAnExistingFileAppends)
{
   this->m_directory.write(L"veri.bin", "eski");

   ASSERT_TRUE(this->m_file.open());
   ASSERT_TRUE(writeText(this->m_file, "+yeni"));
   ASSERT_TRUE(this->m_file.close());

   EXPECT_EQ("eski+yeni", readBytes(this->m_directory.file(L"veri.bin")));
}

TYPED_TEST(FileContract, HandlesAFileLargerThanTheStreamBuffer)
{
   const std::string large(1'500'000, 'k');

   ASSERT_TRUE(this->m_file.open());
   ASSERT_TRUE(writeText(this->m_file, large));
   EXPECT_EQ(large.size(), this->m_file.readAll().size());
}

// ---------------------------------------------------------------------------------------
// Truncate
// ---------------------------------------------------------------------------------------

TYPED_TEST(FileContract, TruncateEmptiesButKeepsTheFileOpen)
{
   this->m_directory.write(L"veri.bin", "silinecek");
   ASSERT_TRUE(this->m_file.open());

   EXPECT_TRUE(this->m_file.truncate());
   EXPECT_TRUE(this->m_file.isOpen());
   EXPECT_TRUE(this->m_file.readAll().empty());
}

TYPED_TEST(FileContract, WritingAfterTruncateStartsAtTheBeginning)
{
   ASSERT_TRUE(this->m_file.open());
   ASSERT_TRUE(writeText(this->m_file, "uzun eski icerik"));
   ASSERT_TRUE(this->m_file.truncate());
   ASSERT_TRUE(writeText(this->m_file, "yeni"));

   EXPECT_EQ(toBytes("yeni"), this->m_file.readAll());
}

// ---------------------------------------------------------------------------------------
// Impossible folders
// ---------------------------------------------------------------------------------------

// The parent folder is actually a FILE: an ordinary failure, never an exception.
TYPED_TEST(FileContract, OpenReturnsFalseWhenTheParentIsAFile)
{
   this->m_directory.write(L"dosya", "x");
   this->m_file.setFilePath(this->m_directory.path() / L"dosya" / L"alt");

   bool opened {true};
   EXPECT_NO_THROW(opened = this->m_file.open());
   EXPECT_FALSE(opened);
}

TYPED_TEST(FileContract, OpenReturnsFalseWhenTheFolderItselfIsAFile)
{
   this->m_directory.write(L"taken", "x");
   this->m_file.setFilePath(this->m_directory.path() / L"taken");

   EXPECT_FALSE(this->m_file.open());
}

// create_directories() reports "nothing created" for such a path, although the folder is there.
TYPED_TEST(FileContract, OpenAcceptsAFolderWithATrailingSeparator)
{
   this->m_file.setFilePath(this->m_directory.path().wstring() + L"\\new\\folder\\");

   EXPECT_TRUE(this->m_file.open());
}

// ---------------------------------------------------------------------------------------
// Text files: OTextFile and OIniFile share the same ITextFile contract
// ---------------------------------------------------------------------------------------

namespace
{
   template <typename T>
   class TextFileContract : public testing::Test
   {
      protected:
         // Puts the given bytes on disk and reads the file back as text.
         std::wstring decode(std::string_view bytes)
         {
            m_directory.write(L"metin.txt", bytes);
            EXPECT_TRUE(m_file.open());

            return m_file.readAllText();
         }

         TemporaryDirectory m_directory;
         T                  m_file {L"nesne", L"metin.txt", m_directory.path()};
   };

   using TextFileTypes = testing::Types<OTextFile, OIniFile>;
   TYPED_TEST_CASE(TextFileContract, TextFileTypes);
}

TYPED_TEST(TextFileContract, RoundTripsUnicode)
{
   const std::wstring text {L"Ay\u0131z\u0131t \u011F\u00FC\u015F\u0130\u00F6\u00E7 \u20AC \u65E5\u672C \U0001F600\r\nsatir\t2"};

   ASSERT_TRUE(this->m_file.open());
   ASSERT_TRUE(this->m_file.appendText(text));
   EXPECT_EQ(text, this->m_file.readAllText());
}

// The on-disk format is UTF-8 without a BOM.
TYPED_TEST(TextFileContract, StoresUtf8WithoutABom)
{
   ASSERT_TRUE(this->m_file.open());
   ASSERT_TRUE(this->m_file.appendText(L"\u015F"));
   ASSERT_TRUE(this->m_file.close());

   EXPECT_EQ("\xC5\x9F", readBytes(this->m_directory.file(L"metin.txt")));
}

TYPED_TEST(TextFileContract, AppendsInOrder)
{
   ASSERT_TRUE(this->m_file.open());
   ASSERT_TRUE(this->m_file.appendText(L"a"));
   ASSERT_TRUE(this->m_file.appendText(L""));
   ASSERT_TRUE(this->m_file.appendText(L"b"));

   EXPECT_EQ(L"ab", this->m_file.readAllText());
}

TYPED_TEST(TextFileContract, ClosedFileRefusesText)
{
   EXPECT_FALSE(this->m_file.appendText(L"x"));
   EXPECT_TRUE(this->m_file.readAllText().empty());
}

TYPED_TEST(TextFileContract, EmptyFileReadsAsEmptyText)
{
   EXPECT_EQ(L"", this->decode(""));
}

TYPED_TEST(TextFileContract, SkipsAUtf8Bom)
{
   EXPECT_EQ(L"\u015F!", this->decode("\xEF\xBB\xBF\xC5\x9F!"));
}

TYPED_TEST(TextFileContract, ABomAloneIsEmptyText)
{
   EXPECT_EQ(L"", this->decode("\xEF\xBB\xBF"));
}

// A partial BOM (two bytes) is not a BOM; it decodes to U+FFFD as broken UTF-8, no crash.
TYPED_TEST(TextFileContract, APartialBomIsNotSkipped)
{
   EXPECT_NE(std::wstring::npos, this->decode("\xEF\xBB").find(L'\uFFFD'));
}

// What the old Notepad saved as "Unicode".
TYPED_TEST(TextFileContract, ReadsUtf16LittleEndianWithBom)
{
   using namespace std::string_view_literals;
   EXPECT_EQ(L"A\u015F", this->decode("\xFF\xFE" "A\0" "\x5F\x01"sv));
}

TYPED_TEST(TextFileContract, Utf16BomAloneIsEmptyText)
{
   EXPECT_EQ(L"", this->decode("\xFF\xFE"));
}

// Odd byte count: the unfinished last unit is dropped and nothing is read out of bounds.
TYPED_TEST(TextFileContract, Utf16WithADanglingByteDropsIt)
{
   using namespace std::string_view_literals;
   EXPECT_EQ(L"A", this->decode("\xFF\xFE" "A\0" "B"sv));
}

TYPED_TEST(TextFileContract, InvalidUtf8BecomesReplacementCharacters)
{
   const std::wstring text {this->decode("a\xFF\xC5z")};

   EXPECT_EQ(L'a', text.front());
   EXPECT_EQ(L'z', text.back());
   EXPECT_NE(std::wstring::npos, text.find(L'\uFFFD'));
}

TYPED_TEST(TextFileContract, EmbeddedNullsSurvive)
{
   using namespace std::string_literals;
   const std::wstring text {L"a\0b"s};

   ASSERT_TRUE(this->m_file.open());
   ASSERT_TRUE(this->m_file.appendText(text));
   EXPECT_EQ(text, this->m_file.readAllText());
}

// An unpaired surrogate has no UTF-8 form; the loss stays limited to one U+FFFD.
TYPED_TEST(TextFileContract, LoneSurrogateIsReplacedNotDropped)
{
   const std::wstring text {L'a', static_cast<wchar_t>(0xD800), L'b'};

   ASSERT_TRUE(this->m_file.open());
   ASSERT_TRUE(this->m_file.appendText(text));
   EXPECT_EQ(L"a\uFFFDb", this->m_file.readAllText());
}
