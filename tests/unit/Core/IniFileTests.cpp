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

#include "framework/Core/IO/File/OIniFile.hpp"
#include "framework/Core/Settings/OProgramSettings.hpp"
#include "support/ObjectContract.hpp"
#include "support/TemporaryDirectory.hpp"

using anka::Core::File::OIniFile;
using anka::Core::Settings::OProgramSettings;
using ayzit::Tests::readBytes;
using ayzit::Tests::TemporaryDirectory;
namespace fs = std::filesystem;

namespace
{
   class IniFileTest : public testing::Test
   {
      protected:
         // Puts the content on disk and parses it.
         void parse(std::string_view content)
         {
            m_directory.write(L"a.ini", content);
            ASSERT_TRUE(m_ini.readSections());
         }

         // Reads the file on disk through a FRESH object, so in-memory state cannot help the result.
         std::wstring reloaded(const std::wstring& section, const std::wstring& key) const
         {
            OIniFile fresh {L"taze", L"a.ini", m_directory.path()};
            EXPECT_TRUE(fresh.readSections());

            return fresh.getValue(section, key);
         }

         std::string content(void) const { return readBytes(m_directory.file(L"a.ini")); }

         TemporaryDirectory m_directory;
         OIniFile           m_ini {L"ini", L"a.ini", m_directory.path()};
   };
}

// ---------------------------------------------------------------------------------------
// Parsing
// ---------------------------------------------------------------------------------------

TEST_F(IniFileTest, ReadsKeysPerSection)
{
   parse("[A]\nx=1\ny=2\n[B]\nx=3\n");

   EXPECT_EQ(L"1", m_ini.getValue(L"A", L"x"));
   EXPECT_EQ(L"2", m_ini.getValue(L"A", L"y"));
   EXPECT_EQ(L"3", m_ini.getValue(L"B", L"x"));
}

TEST_F(IniFileTest, MissingSectionOrKeyIsEmpty)
{
   parse("[A]\nx=1\n");

   EXPECT_EQ(L"", m_ini.getValue(L"A", L"yok"));
   EXPECT_EQ(L"", m_ini.getValue(L"yok", L"x"));
   EXPECT_EQ(L"", m_ini.getValue(L"", L""));
}

TEST_F(IniFileTest, LookupIsCaseSensitive)
{
   parse("[A]\nx=1\n");

   EXPECT_EQ(L"", m_ini.getValue(L"a", L"x"));
   EXPECT_EQ(L"", m_ini.getValue(L"A", L"X"));
}

struct IniCase
{
   const char*    line;       // the line inside section [S]
   const wchar_t* value;      // the value expected for key k
};

class IniLineTest : public IniFileTest, public testing::WithParamInterface<IniCase> {};

TEST_P(IniLineTest, IsParsed)
{
   parse(std::string {"[S]\n"} + GetParam().line + "\n");

   EXPECT_EQ(GetParam().value, m_ini.getValue(L"S", L"k"));
}

INSTANTIATE_TEST_CASE_P(Values, IniLineTest, testing::Values(
   IniCase {"k=v", L"v"},
   IniCase {"  k  =  v  ", L"v"},
   IniCase {"\tk\t=\tv\t", L"v"},
   IniCase {"k=v\r", L"v"},
   IniCase {"k=", L""},
   IniCase {"k=   ", L""},
   IniCase {"k=a b  c", L"a b  c"},
   IniCase {"k=a=b=c", L"a=b=c"},
   IniCase {"k==", L"="},
   IniCase {"k=[x]", L"[x]"},
   IniCase {"k=v ; yorum degil", L"v ; yorum degil"},
   IniCase {"k=C:\\Klasor\\\xC5\x9F", L"C:\\Klasor\\\u015F"}), );

INSTANTIATE_TEST_CASE_P(Ignored, IniLineTest, testing::Values(
   IniCase {";k=v", L""},
   IniCase {"#k=v", L""},
   IniCase {"  ; k=v", L""},
   IniCase {"k", L""},
   IniCase {"=v", L""},
   IniCase {"   =v", L""},
   IniCase {"", L""}), );

TEST_F(IniFileTest, FirstDuplicateKeyWins)
{
   parse("[A]\nx=ilk\nx=son\n");

   EXPECT_EQ(L"ilk", m_ini.getValue(L"A", L"x"));
}

TEST_F(IniFileTest, ReopenedSectionIsMerged)
{
   parse("[A]\nx=1\n[B]\nz=0\n[A]\ny=2\n");

   EXPECT_EQ(L"1", m_ini.getValue(L"A", L"x"));
   EXPECT_EQ(L"2", m_ini.getValue(L"A", L"y"));
}

TEST_F(IniFileTest, PairsBeforeAnySectionAreIgnored)
{
   parse("x=1\n[A]\ny=2\n");

   EXPECT_EQ(L"", m_ini.getValue(L"", L"x"));
   EXPECT_EQ(L"", m_ini.getValue(L"A", L"x"));
   EXPECT_EQ(L"2", m_ini.getValue(L"A", L"y"));
}

TEST_F(IniFileTest, SectionNamesAreTrimmed)
{
   parse("  [  A B  ]  \nx=1\n");

   EXPECT_EQ(L"1", m_ini.getValue(L"A B", L"x"));
}

// "[]" and "[A" are not valid headers: the previous section stays active.
TEST_F(IniFileTest, MalformedHeadersDoNotSwitchSections)
{
   parse("[A]\n[]\nx=1\n[B\ny=2\nC]\nz=3\n");

   EXPECT_EQ(L"1", m_ini.getValue(L"A", L"x"));
   EXPECT_EQ(L"2", m_ini.getValue(L"A", L"y"));
   EXPECT_EQ(L"3", m_ini.getValue(L"A", L"z"));
}

TEST_F(IniFileTest, LastLineNeedsNoNewline)
{
   parse("[A]\nx=1");

   EXPECT_EQ(L"1", m_ini.getValue(L"A", L"x"));
}

TEST_F(IniFileTest, ReadsWindowsLineEndingsAndUtf8Bom)
{
   parse("\xEF\xBB\xBF[A]\r\nx=1\r\n\r\ny=2\r\n");

   EXPECT_EQ(L"1", m_ini.getValue(L"A", L"x"));
   EXPECT_EQ(L"2", m_ini.getValue(L"A", L"y"));
}

TEST_F(IniFileTest, EmptyAndGarbageFilesParseToNothing)
{
   for (const char* content : {"", "\n\n\n", "rastgele metin", "[", "]", "=", "\xFF\x01\x02"}) {
      parse(content);
      EXPECT_EQ(L"", m_ini.getValue(L"A", L"x")) << content;
   }
}

// Reading again must drop the old in-memory values completely.
TEST_F(IniFileTest, RereadingReplacesTheOldValues)
{
   parse("[A]\nx=1\ny=2\n");
   parse("[A]\nx=9\n");

   EXPECT_EQ(L"9", m_ini.getValue(L"A", L"x"));
   EXPECT_EQ(L"", m_ini.getValue(L"A", L"y"));
}

TEST_F(IniFileTest, ReadingAMissingFileCreatesItEmpty)
{
   EXPECT_TRUE(m_ini.readSections());
   EXPECT_TRUE(fs::exists(m_directory.file(L"a.ini")));
   EXPECT_FALSE(m_ini.isOpen());
}

TEST_F(IniFileTest, ReadingFailsWhenTheFileCannotBeOpened)
{
   fs::create_directories(m_directory.path() / L"a.ini");

   EXPECT_FALSE(m_ini.readSections());
}

TEST_F(IniFileTest, HandlesManySectionsAndKeys)
{
   std::string text;
   for (int s {0}; s < 100; ++s) {
      text += "[S" + std::to_string(s) + "]\n";
      for (int k {0}; k < 50; ++k)
         text += "k" + std::to_string(k) + "=" + std::to_string(s * k) + "\n";
   }

   parse(text);
   EXPECT_EQ(std::to_wstring(99 * 49), m_ini.getValue(L"S99", L"k49"));
}

// ---------------------------------------------------------------------------------------
// Writing
// ---------------------------------------------------------------------------------------

TEST_F(IniFileTest, SetValuePersistsImmediately)
{
   ASSERT_TRUE(m_ini.setValue(L"A", L"x", L"\u015Feker"));

   EXPECT_EQ(L"\u015Feker", m_ini.getValue(L"A", L"x"));
   EXPECT_EQ(L"\u015Feker", reloaded(L"A", L"x"));
}

TEST_F(IniFileTest, WrittenFormatIsPlainIni)
{
   ASSERT_TRUE(m_ini.setValue(L"A", L"x", L"1"));
   ASSERT_TRUE(m_ini.setValue(L"A", L"y", L""));

   EXPECT_EQ("[A]\nx=1\ny=\n\n", content());
}

TEST_F(IniFileTest, OverwritingKeepsASingleEntry)
{
   ASSERT_TRUE(m_ini.setValue(L"A", L"x", L"uzun eski deger"));
   ASSERT_TRUE(m_ini.setValue(L"A", L"x", L"2"));

   EXPECT_EQ("[A]\nx=2\n\n", content());
}

TEST_F(IniFileTest, SettingOneKeyKeepsTheOthers)
{
   parse("[A]\nx=1\ny=2\n[B]\nz=3\n");
   ASSERT_TRUE(m_ini.setValue(L"A", L"x", L"9"));

   EXPECT_EQ(L"9", reloaded(L"A", L"x"));
   EXPECT_EQ(L"2", reloaded(L"A", L"y"));
   EXPECT_EQ(L"3", reloaded(L"B", L"z"));
}

TEST_F(IniFileTest, WritingLeavesNoTemporaryFile)
{
   ASSERT_TRUE(m_ini.setValue(L"A", L"x", L"1"));

   EXPECT_FALSE(fs::exists(m_directory.file(L"a.ini.tmp")));
}

// A stale .tmp left behind by a crash must not leak into the new content.
TEST_F(IniFileTest, StaleTemporaryFileIsOverwritten)
{
   m_directory.write(L"a.ini.tmp", "[Eski]\ncok=uzun bir eski icerik\n");
   ASSERT_TRUE(m_ini.setValue(L"A", L"x", L"1"));

   EXPECT_EQ("[A]\nx=1\n\n", content());
}

// When the target cannot be replaced: report false and leave no half-written file.
TEST_F(IniFileTest, FailedReplaceReportsAndCleansUp)
{
   fs::create_directories(m_directory.path() / L"a.ini" / L"dolu");

   EXPECT_FALSE(m_ini.setValue(L"A", L"x", L"1"));
   EXPECT_FALSE(fs::exists(m_directory.file(L"a.ini.tmp")));
}

TEST_F(IniFileTest, WriteCreatesTheFolder)
{
   OIniFile ini {L"x", L"b.ini", m_directory.path() / L"yeni" / L"klasor"};

   EXPECT_TRUE(ini.setValue(L"A", L"x", L"1"));
   EXPECT_TRUE(fs::exists(m_directory.path() / L"yeni" / L"klasor" / L"b.ini"));
}

TEST_F(IniFileTest, GenerateDefaultsWipesMemoryAndDisk)
{
   parse("[A]\nx=1\n");
   ASSERT_TRUE(m_ini.generateDefaults());

   EXPECT_EQ(L"", m_ini.getValue(L"A", L"x"));
   EXPECT_EQ("", content());
}

// Outer spaces are written but trimmed on read: memory and disk differ here by design.
TEST_F(IniFileTest, OuterSpacesDoNotSurviveAReload)
{
   ASSERT_TRUE(m_ini.setValue(L"A", L"x", L"  a  "));

   EXPECT_EQ(L"  a  ", m_ini.getValue(L"A", L"x"));
   EXPECT_EQ(L"a", reloaded(L"A", L"x"));
}

TEST_F(IniFileTest, ValuesContainingEqualsAndBracketsSurviveAReload)
{
   for (const std::wstring& value : {L"a=b", L"[x]", L";x", L"#x", L"=", L"\"tirnak\""}) {
      ASSERT_TRUE(m_ini.setValue(L"A", L"x", value));
      EXPECT_EQ(value, reloaded(L"A", L"x"));
   }
}

// ---------------------------------------------------------------------------------------
// OProgramSettings: a thin facade over settings.ini
// ---------------------------------------------------------------------------------------

TEST(ProgramSettingsTest, StoresInSettingsIni)
{
   const TemporaryDirectory directory;
   OProgramSettings         settings {L"ayar", directory.path()};

   ASSERT_TRUE(settings.setValue(L"A", L"x", L"1"));
   EXPECT_EQ(L"1", settings.getValue(L"A", L"x"));
   EXPECT_EQ("[A]\nx=1\n\n", readBytes(directory.file(L"settings.ini")));
}

TEST(ProgramSettingsTest, LoadsWhatAnotherInstanceSaved)
{
   const TemporaryDirectory directory;
   OProgramSettings         writer {L"yazan", directory.path()};
   OProgramSettings         reader {L"okuyan", directory.path()};

   ASSERT_TRUE(writer.setValue(L"A", L"x", L"1"));
   EXPECT_EQ(L"", reader.getValue(L"A", L"x"));   // unaware until load()

   ASSERT_TRUE(reader.load());
   EXPECT_EQ(L"1", reader.getValue(L"A", L"x"));
}

TEST(ProgramSettingsTest, LoadOnAFreshFolderSucceedsEmpty)
{
   const TemporaryDirectory directory;
   OProgramSettings         settings {L"ayar", directory.path() / L"yok"};

   EXPECT_TRUE(settings.load());
   EXPECT_EQ(L"", settings.getValue(L"A", L"x"));
}

TEST(ProgramSettingsTest, SaveWritesTheLoadedContentBack)
{
   const TemporaryDirectory directory;
   directory.write(L"settings.ini", "; yorum\n[A]\n x = 1 \n");
   OProgramSettings settings {L"ayar", directory.path()};

   ASSERT_TRUE(settings.load());
   ASSERT_TRUE(settings.save());
   EXPECT_EQ("[A]\nx=1\n\n", readBytes(directory.file(L"settings.ini")));
}

TEST(ProgramSettingsTest, HonoursTheObjectContract)
{
   const TemporaryDirectory directory;
   OProgramSettings         settings {L"ayar", directory.path()};

   EXPECT_EQ(L"ayar", settings.getName());
   ayzit::Tests::expectObjectContract(settings);
}
