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

#include "AyzitLinks.hpp"
#include "AyzitPaths.hpp"
#include "framework/Core/IO/Folder/KnownFolders.hpp"
#include "support/RepositoryRoot.hpp"
#include "support/TemporaryDirectory.hpp"

#include <map>
#include <regex>
#include <set>

namespace fs = std::filesystem;
using ayzit::Tests::readBytes;
using ayzit::Tests::repositoryRoot;

// The two .resw files and the code that asks for their keys are only tied together by text.
// Nothing in the build notices a missing key, so these tests do.

namespace
{
   using Strings = std::map<std::string, std::string>;

   Strings parseResw(const char* language)
   {
      const std::string xml {readBytes(repositoryRoot() / L"Strings" / language / L"Resources.resw")};
      const std::regex  entry {R"re(<data name="([^"]+)"[^>]*>\s*<value>([^<]*)</value>)re"};

      Strings strings;
      for (std::sregex_iterator it {xml.begin(), xml.end(), entry}; it != std::sregex_iterator {}; ++it)
         strings.emplace((*it)[1], (*it)[2]);

      return strings;
   }

   // Every match of the pattern's first group in the application's own sources.
   std::set<std::string> collect(const std::regex& pattern, const std::wstring& extension)
   {
      std::set<std::string> found;
      for (const fs::directory_entry& file : fs::directory_iterator {repositoryRoot()}) {
         if (file.path().extension() != extension)
            continue;
         const std::string text {readBytes(file.path())};
         for (std::sregex_iterator it {text.begin(), text.end(), pattern}; it != std::sregex_iterator {}; ++it)
            found.insert((*it)[1]);
      }

      return found;
   }

   std::set<std::string> placeholdersOf(const std::string& text)
   {
      const std::regex      pattern {R"(\{\d*\})"};
      std::set<std::string> found;
      for (std::sregex_iterator it {text.begin(), text.end(), pattern}; it != std::sregex_iterator {}; ++it)
         found.insert(it->str());

      return found;
   }

   class ResourceTest : public testing::Test
   {
      protected:
         const Strings m_english {parseResw("en-US")};
         const Strings m_turkish {parseResw("tr-TR")};
   };
}

TEST_F(ResourceTest, BothLanguagesParse)
{
   EXPECT_GT(m_english.size(), 50u);
   EXPECT_GT(m_turkish.size(), 50u);
}

TEST_F(ResourceTest, BothLanguagesHaveExactlyTheSameKeys)
{
   for (const auto& [key, value] : m_english)
      EXPECT_TRUE(m_turkish.contains(key)) << "missing in tr-TR: " << key;
   for (const auto& [key, value] : m_turkish)
      EXPECT_TRUE(m_english.contains(key)) << "missing in en-US: " << key;
}

TEST_F(ResourceTest, NoTextIsEmpty)
{
   for (const Strings* strings : {&m_english, &m_turkish})
      for (const auto& [key, value] : *strings)
         EXPECT_FALSE(value.empty()) << key;
}

// A translation that loses "{0}" would silently drop the file name from a message.
TEST_F(ResourceTest, TranslationsKeepTheirPlaceholders)
{
   for (const auto& [key, value] : m_english)
      if (const auto translated = m_turkish.find(key); translated != m_turkish.end())
         EXPECT_EQ(placeholdersOf(value), placeholdersOf(translated->second)) << key;
}

TEST_F(ResourceTest, EveryKeyRequestedByTheCodeExists)
{
   const std::set<std::string> keys {collect(std::regex {R"re(\btext\(L"([^"]+)"\))re"}, L".cpp")};
   ASSERT_FALSE(keys.empty());

   for (const std::string& key : keys)
      EXPECT_TRUE(m_english.contains(key)) << key;
}

// An x:Uid without any "<Uid>.<Property>" entry localizes nothing.
TEST_F(ResourceTest, EveryXamlUidHasAnEntry)
{
   const std::set<std::string> uids {collect(std::regex {R"re(x:Uid="([^"]+)")re"}, L".xaml")};
   ASSERT_FALSE(uids.empty());

   for (const std::string& uid : uids) {
      const auto entry = m_english.lower_bound(uid + ".");
      EXPECT_TRUE(entry != m_english.end() && entry->first.starts_with(uid + ".")) << uid;
   }
}

// ---------------------------------------------------------------------------------------

TEST(AyzitLinksTest, LinksArePlainHttps)
{
   for (const std::wstring_view link : {ayzit::Links::homepage, ayzit::Links::repository}) {
      EXPECT_TRUE(link.starts_with(L"https://"));
      EXPECT_EQ(std::wstring_view::npos, link.find(L' '));
   }
}

// The app's own data folder: created on demand. It is removed again only when this test
// created it, so an installed Ayzit never loses its settings.
TEST(AyzitPathsTest, UserDataDirectoryIsBelowLocalAppData)
{
   const fs::path expected {anka::Core::IO::KnownFolders::localAppData() / L"Ayzit"};
   const bool     existed {fs::exists(expected)};

   EXPECT_EQ(expected.wstring(), ayzit::Paths::userDataDirectory().wstring());
   EXPECT_TRUE(fs::is_directory(expected));

   std::error_code ignored;
   if (!existed)
      fs::remove(expected, ignored);   // removes an empty folder only
}

// ---------------------------------------------------------------------------------------
// Version: the About dialog, the executable and the installer each carry their own copy
// ---------------------------------------------------------------------------------------

namespace
{
   // The first group of the pattern's first match in a repository file; empty when absent.
   std::string firstMatch(const wchar_t* file, const char* pattern)
   {
      const std::string text {readBytes(repositoryRoot() / file)};
      std::smatch       match;

      return std::regex_search(text, match, std::regex {pattern}) ? match[1].str() : std::string {};
   }
}

// A release once shipped with the previous version in its About dialog. The installer script is
// the reference here; every other place has to agree with it.
TEST_F(ResourceTest, AboutDialogShowsTheReleasedVersion)
{
   const std::string version {firstMatch(L"Ayzit.iss", R"re(#define MyAppVersion "([^"]+)")re")};
   ASSERT_FALSE(version.empty());

   EXPECT_EQ("Version " + version, m_english.at("AboutVersion"));
   EXPECT_EQ("S\xC3\xBCr\xC3\xBCm " + version, m_turkish.at("AboutVersion"));
}

TEST(VersionTest, ExecutableAndInstallerCarryTheSameVersion)
{
   const std::string version {firstMatch(L"Ayzit.iss", R"re(#define MyAppVersion "([^"]+)")re")};

   EXPECT_EQ(version + ".0", firstMatch(L"Ayzit.iss", R"re(#define MyAppVersionInfo "([^"]+)")re"));
   EXPECT_EQ(version + ".0", firstMatch(L"Ayzit.rc", R"re(AYZIT_VERSION_STR\s+"([^"]+)")re"));

   std::string numeric {firstMatch(L"Ayzit.rc", R"re(AYZIT_VERSION\s+([\d,]+))re")};
   std::replace(numeric.begin(), numeric.end(), ',', '.');
   EXPECT_EQ(version + ".0", numeric);
}
