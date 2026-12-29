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

#include "OAyzitSettings.hpp"
#include "framework/Core/IO/File/OIniFile.hpp"
#include "framework/Core/IO/Folder/KnownFolders.hpp"
#include "support/ObjectContract.hpp"
#include "support/TemporaryDirectory.hpp"

using anka::Core::File::OIniFile;
using ayzit::Localization::Language;
using ayzit::Settings::IAyzitSettings;
using ayzit::Settings::OAyzitSettings;
using ayzit::Tests::TemporaryDirectory;
namespace KnownFolders = anka::Core::IO::KnownFolders;

namespace
{
   class AyzitSettingsTest : public testing::Test
   {
      protected:
         // Puts an ini on disk and loads it.
         void load(std::string_view ini)
         {
            m_directory.write(L"settings.ini", ini);
            ASSERT_TRUE(m_settings.load());
         }

         // The raw text on disk, read through the independent ini parser.
         std::wstring stored(const std::wstring& section, const std::wstring& key) const
         {
            OIniFile ini {L"reader", L"settings.ini", m_directory.path()};
            EXPECT_TRUE(ini.readSections());

            return ini.getValue(section, key);
         }

         TemporaryDirectory m_directory;
         OAyzitSettings     m_settings {L"settings", m_directory.path()};
   };

   void expectWindowDefaults(const IAyzitSettings& settings)
   {
      EXPECT_EQ(340, settings.getMainWindowPosX());
      EXPECT_EQ(200, settings.getMainWindowPosY());
      EXPECT_EQ(1280, settings.getMainWindowClientWidth());
      EXPECT_EQ(720, settings.getMainWindowClientHeight());
      EXPECT_FALSE(settings.isAlwaysOnTopEnabled());
   }

   void expectViewportDefaults(const IAyzitSettings& settings)
   {
      EXPECT_TRUE(settings.isShowFpsEnabled());
      EXPECT_TRUE(settings.isShowModelInfoEnabled());
      EXPECT_FALSE(settings.isVsyncEnabled());
      EXPECT_TRUE(settings.isShowGridEnabled());
      EXPECT_TRUE(settings.isShowSkyboxEnabled());
      EXPECT_EQ(0, settings.getViewPreset());
      EXPECT_EQ(0, settings.getShadingMode());
      EXPECT_EQ(0, settings.getFillMode());
   }

   void expectOtherDefaults(const IAyzitSettings& settings)
   {
      EXPECT_FALSE(settings.getLanguage().has_value());
      EXPECT_TRUE(settings.isFileTypesRegistrationEnabled());
      EXPECT_TRUE(settings.isConvertVerbRegistrationEnabled());
      EXPECT_EQ(L"", settings.getLastOpenDirectory());
      EXPECT_EQ(KnownFolders::desktop().wstring(), settings.getConvertOutputDirectory());
      EXPECT_EQ(L"fbx", settings.getConvertFormat());
      EXPECT_TRUE(settings.isConvertEmbedTexturesEnabled());
   }

   void expectAllDefaults(const IAyzitSettings& settings)
   {
      expectWindowDefaults(settings);
      expectViewportDefaults(settings);
      expectOtherDefaults(settings);
   }
}

// ---------------------------------------------------------------------------------------
// Defaults and first run
// ---------------------------------------------------------------------------------------

TEST_F(AyzitSettingsTest, StartsWithDefaultsWithoutTouchingTheDisk)
{
   expectAllDefaults(m_settings);
   EXPECT_FALSE(std::filesystem::exists(m_directory.file(L"settings.ini")));
}

TEST_F(AyzitSettingsTest, HonoursTheObjectContract)
{
   EXPECT_EQ(L"settings", m_settings.getName());
   ayzit::Tests::expectObjectContract(m_settings);
}

TEST_F(AyzitSettingsTest, FirstLoadSeedsTheFileWithDefaults)
{
   ASSERT_TRUE(m_settings.load());

   expectAllDefaults(m_settings);
   EXPECT_EQ(L"340", stored(L"MainWindow", L"pos_x"));
   EXPECT_EQ(L"1", stored(L"Viewport", L"show_grid"));
   EXPECT_EQ(L"0", stored(L"Viewport", L"vsync"));
   EXPECT_EQ(L"fbx", stored(L"Conversion", L"format"));
}

TEST_F(AyzitSettingsTest, LoadSucceedsWithDefaultsWhenTheFileIsUnusable)
{
   std::filesystem::create_directories(m_directory.path() / L"settings.ini");

   EXPECT_TRUE(m_settings.load());
   expectAllDefaults(m_settings);
}

// ---------------------------------------------------------------------------------------
// Integers: every int setting against every kind of text
// ---------------------------------------------------------------------------------------

namespace
{
   struct IntSetting
   {
      const char* section;
      const char* key;
      int         fallback;
      int  (IAyzitSettings::*get)(void) const;
      void (IAyzitSettings::*set)(int);
   };

   const IntSetting k_intSettings[] {
      {"MainWindow", "pos_x", 340, &IAyzitSettings::getMainWindowPosX, &IAyzitSettings::setMainWindowPosX},
      {"MainWindow", "pos_y", 200, &IAyzitSettings::getMainWindowPosY, &IAyzitSettings::setMainWindowPosY},
      {"MainWindow", "client_width", 1280, &IAyzitSettings::getMainWindowClientWidth, &IAyzitSettings::setMainWindowClientWidth},
      {"MainWindow", "client_height", 720, &IAyzitSettings::getMainWindowClientHeight, &IAyzitSettings::setMainWindowClientHeight},
      {"Viewport", "view_preset", 0, &IAyzitSettings::getViewPreset, &IAyzitSettings::setViewPreset},
      {"Viewport", "shading_mode", 0, &IAyzitSettings::getShadingMode, &IAyzitSettings::setShadingMode},
      {"Viewport", "fill_mode", 0, &IAyzitSettings::getFillMode, &IAyzitSettings::setFillMode}};

   std::wstring widen(std::string_view text) { return {text.begin(), text.end()}; }

   class IntSettingTest : public AyzitSettingsTest, public testing::WithParamInterface<IntSetting>
   {
      protected:
         int loaded(const std::string& text)
         {
            load(std::string {"["} + GetParam().section + "]\n" + GetParam().key + "=" + text + "\n");
            return (m_settings.*GetParam().get)();
         }
   };
}

TEST_P(IntSettingTest, ReadsValidNumbers)
{
   EXPECT_EQ(5, loaded("5"));
   EXPECT_EQ(-1920, loaded("-1920"));   // a monitor left of the primary one
   EXPECT_EQ(0, loaded("0"));
   EXPECT_EQ(7, loaded("  +7  "));
   EXPECT_EQ((std::numeric_limits<int>::max)(), loaded("2147483647"));
   EXPECT_EQ((std::numeric_limits<int>::min)(), loaded("-2147483648"));
}

TEST_P(IntSettingTest, FallsBackForMangledText)
{
   for (const char* text : {"", "abc", "-", "2147483648", "-99999999999", "\xC5\x9F"})
      EXPECT_EQ(GetParam().fallback, loaded(text)) << "text: '" << text << "'";
}

TEST_P(IntSettingTest, SetterUpdatesMemoryAndDisk)
{
   for (const int value : {-5, 0, 123456}) {
      (m_settings.*GetParam().set)(value);
      EXPECT_EQ(value, (m_settings.*GetParam().get)());
      EXPECT_EQ(std::to_wstring(value), stored(widen(GetParam().section), widen(GetParam().key)));
   }
}

// The interface promises the default for a mangled value; std::stoi alone would stop at the
// first bad character and turn "12abc" into 12.
TEST_P(IntSettingTest, TrailingGarbageCountsAsMangled)
{
   for (const char* text : {"12abc", "3.7", "1 2", "5-", "0x10"})
      EXPECT_EQ(GetParam().fallback, loaded(text)) << text;
}

TEST_P(IntSettingTest, SpacesAroundANumberAreHarmless)
{
   EXPECT_EQ(2, loaded("  2  "));
   EXPECT_EQ(2, loaded("2\t"));
}

INSTANTIATE_TEST_CASE_P(EveryKey, IntSettingTest, testing::ValuesIn(k_intSettings), );

// ---------------------------------------------------------------------------------------
// Flags: every bool setting against every kind of text
// ---------------------------------------------------------------------------------------

namespace
{
   struct FlagSetting
   {
      const char* section;
      const char* key;
      bool        fallback;
      bool (IAyzitSettings::*get)(void) const;
      void (IAyzitSettings::*set)(bool);
   };

   const FlagSetting k_flagSettings[] {
      {"MainWindow", "always_on_top", false, &IAyzitSettings::isAlwaysOnTopEnabled, &IAyzitSettings::setAlwaysOnTopEnabled},
      {"Shell", "register_file_types", true, &IAyzitSettings::isFileTypesRegistrationEnabled, &IAyzitSettings::setFileTypesRegistrationEnabled},
      {"Shell", "convert_context_menu", true, &IAyzitSettings::isConvertVerbRegistrationEnabled, &IAyzitSettings::setConvertVerbRegistrationEnabled},
      {"Viewport", "show_fps", true, &IAyzitSettings::isShowFpsEnabled, &IAyzitSettings::setShowFpsEnabled},
      {"Viewport", "show_model_info", true, &IAyzitSettings::isShowModelInfoEnabled, &IAyzitSettings::setShowModelInfoEnabled},
      {"Viewport", "vsync", false, &IAyzitSettings::isVsyncEnabled, &IAyzitSettings::setVsyncEnabled},
      {"Viewport", "show_grid", true, &IAyzitSettings::isShowGridEnabled, &IAyzitSettings::setShowGridEnabled},
      {"Viewport", "show_skybox", true, &IAyzitSettings::isShowSkyboxEnabled, &IAyzitSettings::setShowSkyboxEnabled},
      {"Conversion", "embed_textures", true, &IAyzitSettings::isConvertEmbedTexturesEnabled, &IAyzitSettings::setConvertEmbedTexturesEnabled}};

   class FlagSettingTest : public AyzitSettingsTest, public testing::WithParamInterface<FlagSetting>
   {
      protected:
         bool loaded(const std::string& text)
         {
            load(std::string {"["} + GetParam().section + "]\n" + GetParam().key + "=" + text + "\n");
            return (m_settings.*GetParam().get)();
         }
   };
}

TEST_P(FlagSettingTest, ReadsZeroAndOne)
{
   EXPECT_TRUE(loaded("1"));
   EXPECT_FALSE(loaded("0"));
   EXPECT_TRUE(loaded("  1  "));
}

TEST_P(FlagSettingTest, FallsBackForAnythingElse)
{
   for (const char* text : {"", "true", "false", "2", "-1", "01", "yes"})
      EXPECT_EQ(GetParam().fallback, loaded(text)) << "text: '" << text << "'";
}

TEST_P(FlagSettingTest, SetterUpdatesMemoryAndDisk)
{
   for (const bool value : {true, false, true}) {
      (m_settings.*GetParam().set)(value);
      EXPECT_EQ(value, (m_settings.*GetParam().get)());
      EXPECT_EQ(value ? L"1" : L"0", stored(widen(GetParam().section), widen(GetParam().key)));
   }
}

INSTANTIATE_TEST_CASE_P(EveryKey, FlagSettingTest, testing::ValuesIn(k_flagSettings), );

// ---------------------------------------------------------------------------------------
// Texts
// ---------------------------------------------------------------------------------------

namespace
{
   struct TextSetting
   {
      const char* section;
      const char* key;
      std::wstring (IAyzitSettings::*get)(void) const;
      void         (IAyzitSettings::*set)(const std::wstring&);
   };

   const TextSetting k_textSettings[] {
      {"Files", "last_open_dir", &IAyzitSettings::getLastOpenDirectory, &IAyzitSettings::setLastOpenDirectory},
      {"Conversion", "output_dir", &IAyzitSettings::getConvertOutputDirectory, &IAyzitSettings::setConvertOutputDirectory},
      {"Conversion", "format", &IAyzitSettings::getConvertFormat, &IAyzitSettings::setConvertFormat}};

   class TextSettingTest : public AyzitSettingsTest, public testing::WithParamInterface<TextSetting> {};
}

TEST_P(TextSettingTest, SetterUpdatesMemoryAndDisk)
{
   for (const std::wstring& value : {L"gltf2", L"C:\\a b\\\u0130\u015F\u011F", L"\\\\server\\share", L"D:\\x=y;z"}) {
      (m_settings.*GetParam().set)(value);
      EXPECT_EQ(value, (m_settings.*GetParam().get)());
      EXPECT_EQ(value, stored(widen(GetParam().section), widen(GetParam().key)));
   }
}

INSTANTIATE_TEST_CASE_P(EveryKey, TextSettingTest, testing::ValuesIn(k_textSettings), );

// An empty last folder is a valid state ("none yet"); an empty output or format is not.
TEST_F(AyzitSettingsTest, EmptyTextsFallBackWhereAValueIsRequired)
{
   load("[Files]\nlast_open_dir=\n[Conversion]\noutput_dir=\nformat=\n");

   EXPECT_EQ(L"", m_settings.getLastOpenDirectory());
   EXPECT_EQ(KnownFolders::desktop().wstring(), m_settings.getConvertOutputDirectory());
   EXPECT_EQ(L"fbx", m_settings.getConvertFormat());
}

// ---------------------------------------------------------------------------------------
// Language
// ---------------------------------------------------------------------------------------

struct LanguageCase
{
   const char*             text;
   std::optional<Language> language;
};

class LanguageSettingTest : public AyzitSettingsTest, public testing::WithParamInterface<LanguageCase> {};

TEST_P(LanguageSettingTest, IsReadFromItsToken)
{
   load(std::string {"[General]\nlanguage="} + GetParam().text + "\n");

   EXPECT_EQ(GetParam().language, m_settings.getLanguage());
}

INSTANTIATE_TEST_CASE_P(Tokens, LanguageSettingTest, testing::Values(
   LanguageCase {"0", Language::Turkish},
   LanguageCase {"1", Language::English},
   LanguageCase {"", std::nullopt},
   LanguageCase {"2", std::nullopt},
   LanguageCase {"tr", std::nullopt},
   LanguageCase {"00", std::nullopt}), );

TEST_F(AyzitSettingsTest, LanguageIsStoredAsItsToken)
{
   m_settings.setLanguage(Language::Turkish);
   EXPECT_EQ(L"0", stored(L"General", L"language"));

   m_settings.setLanguage(Language::English);
   EXPECT_EQ(L"1", stored(L"General", L"language"));

   m_settings.setLanguage(std::nullopt);
   EXPECT_EQ(L"", stored(L"General", L"language"));
   EXPECT_FALSE(m_settings.getLanguage().has_value());
}

// ---------------------------------------------------------------------------------------
// Whole-file behaviour
// ---------------------------------------------------------------------------------------

TEST_F(AyzitSettingsTest, AnotherInstanceLoadsWhatWasSet)
{
   m_settings.setMainWindowPosX(77);
   m_settings.setVsyncEnabled(true);
   m_settings.setConvertFormat(L"obj");

   OAyzitSettings other {L"other", m_directory.path()};
   ASSERT_TRUE(other.load());
   EXPECT_EQ(77, other.getMainWindowPosX());
   EXPECT_TRUE(other.isVsyncEnabled());
   EXPECT_EQ(L"obj", other.getConvertFormat());
}

// An ini written by an older version lacks the newer keys: they are added, while the values
// the user already had stay untouched.
TEST_F(AyzitSettingsTest, HealsAnOldFileWithoutLosingValues)
{
   load("[MainWindow]\npos_x=12\n[Viewport]\nvsync=1\n");

   EXPECT_EQ(L"12", stored(L"MainWindow", L"pos_x"));
   EXPECT_EQ(L"1", stored(L"Viewport", L"vsync"));
   EXPECT_EQ(L"200", stored(L"MainWindow", L"pos_y"));
   EXPECT_EQ(L"1", stored(L"Conversion", L"embed_textures"));
}

// With both sentinels present the file is considered complete and is not rewritten.
TEST_F(AyzitSettingsTest, ACompleteFileIsLeftAlone)
{
   const std::string ini {"; my comment\n[MainWindow]\npos_x=1\n[Conversion]\nembed_textures=0\n"};
   load(ini);

   EXPECT_EQ(ini, ayzit::Tests::readBytes(m_directory.file(L"settings.ini")));
}

// Keys this version does not know (written by a newer one) survive a change.
TEST_F(AyzitSettingsTest, UnknownKeysSurvive)
{
   load("[Future]\nkey=42\n");
   m_settings.setVsyncEnabled(true);

   EXPECT_EQ(L"42", stored(L"Future", L"key"));
}

namespace
{
   void changeEverything(OAyzitSettings& settings)
   {
      for (const IntSetting& setting : k_intSettings)
         (settings.*setting.set)(999);
      for (const FlagSetting& setting : k_flagSettings)
         (settings.*setting.set)(!setting.fallback);
      for (const TextSetting& setting : k_textSettings)
         (settings.*setting.set)(L"changed");
      settings.setLanguage(Language::Turkish);
   }
}

TEST_F(AyzitSettingsTest, ResetRestoresAndPersistsEveryDefault)
{
   changeEverything(m_settings);
   m_settings.resetToDefaults();
   expectAllDefaults(m_settings);

   OAyzitSettings fresh {L"fresh", m_directory.path()};
   ASSERT_TRUE(fresh.load());
   expectAllDefaults(fresh);
}

TEST_F(AyzitSettingsTest, SaveReportsAnUnwritableTarget)
{
   EXPECT_TRUE(m_settings.save());

   std::filesystem::remove(m_directory.file(L"settings.ini"));
   std::filesystem::create_directories(m_directory.path() / L"settings.ini" / L"occupied");
   EXPECT_FALSE(m_settings.save());
}
