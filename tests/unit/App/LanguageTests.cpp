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

#include "Language.hpp"

using ayzit::Localization::fromBcp47;
using ayzit::Localization::Language;
using ayzit::Localization::toBcp47;

// Both functions are constexpr, so the compiler can check the mapping too.
static_assert(toBcp47(Language::Turkish) == L"tr-TR");
static_assert(toBcp47(Language::English) == L"en-US");
static_assert(fromBcp47(toBcp47(Language::Turkish)) == Language::Turkish);
static_assert(fromBcp47(toBcp47(Language::English)) == Language::English);

class TurkishTagTest : public testing::TestWithParam<const wchar_t*> {};

TEST_P(TurkishTagTest, SelectsTurkish)
{
   EXPECT_EQ(Language::Turkish, fromBcp47(GetParam()));
}

INSTANTIATE_TEST_CASE_P(Tags, TurkishTagTest, testing::Values(L"tr", L"tr-TR", L"tr-CY", L"tr-Latn-TR"), );

// Everything that is not Turkish falls back to English, the default UI language.
class OtherTagTest : public testing::TestWithParam<const wchar_t*> {};

TEST_P(OtherTagTest, SelectsEnglish)
{
   EXPECT_EQ(Language::English, fromBcp47(GetParam()));
}

INSTANTIATE_TEST_CASE_P(Tags, OtherTagTest, testing::Values(L"en-US", L"en-GB", L"de-DE", L"az-Latn-AZ", L"", L"t", L"-tr", L" tr", L"en-TR"), );

TEST(LanguageTest, AcceptsAViewThatIsNotNullTerminated)
{
   const std::wstring_view text {L"tr-TR,en-US"};

   EXPECT_EQ(Language::Turkish, fromBcp47(text.substr(0, 5)));
   EXPECT_EQ(Language::English, fromBcp47(text.substr(6)));
}

// ---------------------------------------------------------------------------------------
// Only the primary subtag decides, in any letter case
// ---------------------------------------------------------------------------------------

// "trv" is Taroko (Taiwan), "tru" is Turoyo: a three-letter language that merely begins with
// "tr" is not Turkish.
TEST(LanguageTest, ThreeLetterLanguagesStartingWithTrAreNotTurkish)
{
   EXPECT_EQ(Language::English, fromBcp47(L"trv-TW"));
   EXPECT_EQ(Language::English, fromBcp47(L"tru"));
}

// BCP-47 tags are case insensitive, so "TR-tr" is still Turkish.
TEST(LanguageTest, TagsAreCaseInsensitive)
{
   for (const wchar_t* tag : {L"TR-tr", L"TR", L"Tr", L"tR-TR", L"TR_tr"})
      EXPECT_EQ(Language::Turkish, fromBcp47(tag)) << tag;
}

TEST(LanguageTest, FragmentsOfATagAreNotTurkish)
{
   for (const wchar_t* tag : {L"t", L"-tr", L"-", L"t-r", L"rt", L"en-TR"})
      EXPECT_EQ(Language::English, fromBcp47(tag)) << tag;
}
