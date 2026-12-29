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

#include "LocalizedDialog.hpp"
#include "framework/GUI/Dialog/ODialogService.hpp"
#include "support/ObjectContract.hpp"

using namespace anka::GUI::Dialog;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using winrt::Microsoft::UI::Xaml::Media::SolidColorBrush;

namespace
{
   constexpr std::uint32_t argb(winrt::Windows::UI::Color color)
   {
      return (std::uint32_t {color.A} << 24) | (std::uint32_t {color.R} << 16) | (std::uint32_t {color.G} << 8) | color.B;
   }

   std::uint32_t colorOf(const Media::Brush& brush) { return argb(brush.as<SolidColorBrush>().Color()); }

   class DialogServiceTest : public testing::Test
   {
      protected:
         void SetUp() override
         {
            m_service.configure(DialogChrome {});
            m_service.setHost(m_root);
         }

         void TearDown() override
         {
            if (onScreen())
               onScreen().Hide();
            Application::Current().Resources().entries().clear();
         }

         static ContentDialog onScreen(void) { return ContentDialog::current(); }

         // The callback that logs its name.
         DialogCallback log(const char* name) { return [this, name] { m_log.push_back(name); }; }

         static FontIcon  icon(void) { return header().Children().GetAt(0).as<FontIcon>(); }
         static TextBlock title(void) { return header().Children().GetAt(1).as<TextBlock>(); }
         static TextBlock body(void) { return onScreen().Content().as<TextBlock>(); }

         ODialogService&          m_service {ODialogService::getInstance()};
         XamlRoot                 m_root;
         std::vector<std::string> m_log;

      private:
         static StackPanel header(void) { return onScreen().Title().as<StackPanel>(); }
   };

   using Log = std::vector<std::string>;
}

TEST_F(DialogServiceTest, HonoursTheObjectContract)
{
   EXPECT_EQ(L"DialogServiceObject", m_service.getName());
   ayzit::Tests::expectObjectContract(m_service);
}

TEST(DialogRequestTest, DefaultsAreUsableAsTheyAre)
{
   EXPECT_EQ(DialogSeverity::Information, DialogRequest {}.severity);
   EXPECT_EQ(L"Cancel", DialogChoice {}.cancelCaption);
   EXPECT_EQ(L"OK", DialogChrome {}.okCaption);
   EXPECT_EQ(0xFF5AF2DDu, DialogChrome {}.accentColor);
   EXPECT_EQ(0xFFDBF7F1u, DialogChrome {}.bodyColor);
}

// ---------------------------------------------------------------------------------------
// Message
// ---------------------------------------------------------------------------------------

TEST_F(DialogServiceTest, AMessageShowsItsTextsOnTheHost)
{
   m_service.showMessage({.title = L"T\u0131tle", .message = L"Body"});

   ASSERT_TRUE(static_cast<bool>(onScreen()));
   EXPECT_EQ(m_root, onScreen().XamlRoot());
   EXPECT_EQ(L"T\u0131tle", title().Text());
   EXPECT_EQ(L"Body", body().Text());
   EXPECT_EQ(L"OK", onScreen().PrimaryButtonText());
   EXPECT_TRUE(onScreen().CloseButtonText().empty());
   EXPECT_EQ(ContentDialogButton::Primary, onScreen().DefaultButton());
}

TEST_F(DialogServiceTest, AcknowledgingRunsTheCallbackOnce)
{
   m_service.showMessage({}, log("ok"));
   EXPECT_TRUE(m_log.empty());
   onScreen().close(ContentDialogResult::Primary);

   EXPECT_EQ(Log {"ok"}, m_log);
   EXPECT_FALSE(static_cast<bool>(onScreen()));
}

TEST_F(DialogServiceTest, EscapingAMessageIsNoAcknowledgement)
{
   m_service.showMessage({}, log("ok"));
   onScreen().close(ContentDialogResult::None);

   EXPECT_TRUE(m_log.empty());
}

TEST_F(DialogServiceTest, CallbacksAreOptional)
{
   m_service.showMessage({});
   onScreen().close(ContentDialogResult::Primary);
   m_service.askQuestion({}, {}, {});
   onScreen().close(ContentDialogResult::None);
   m_service.askChoice({}, {}, {}, {}, {});
   onScreen().close(ContentDialogResult::Secondary);

   EXPECT_FALSE(static_cast<bool>(onScreen()));
}

// The caller's request is usually a temporary that is gone when the user answers.
TEST_F(DialogServiceTest, TheRequestAndCallbacksAreCopied)
{
   {
      auto                 message = std::make_unique<DialogRequest>(DialogRequest {.title = L"t", .message = L"m"});
      const DialogCallback callback {log("ok")};
      m_service.showMessage(*message, callback);
   }
   onScreen().close(ContentDialogResult::Primary);

   EXPECT_EQ(Log {"ok"}, m_log);
}

// ---------------------------------------------------------------------------------------
// Question and choice
// ---------------------------------------------------------------------------------------

struct AnswerCase
{
   ContentDialogResult result;
   const char*         question;
   const char*         choice;
};

class DialogAnswerTest : public DialogServiceTest, public testing::WithParamInterface<AnswerCase> {};

TEST_P(DialogAnswerTest, RoutesToExactlyOneCallback)
{
   m_service.askQuestion({}, log("yes"), log("no"));
   onScreen().close(GetParam().result);
   m_service.askChoice({}, {}, log("first"), log("second"), log("dismissed"));
   onScreen().close(GetParam().result);

   EXPECT_EQ((Log {GetParam().question, GetParam().choice}), m_log);
}

// Backing out is a rejection of a question, but never one of the named choices.
INSTANTIATE_TEST_CASE_P(Results, DialogAnswerTest, testing::Values(
   AnswerCase {ContentDialogResult::Primary, "yes", "first"},
   AnswerCase {ContentDialogResult::Secondary, "no", "second"},
   AnswerCase {ContentDialogResult::None, "no", "dismissed"}), );

TEST_F(DialogServiceTest, CaptionsComeFromTheChromeAndTheChoice)
{
   m_service.configure({.okCaption = L"Tamam", .yesCaption = L"Evet", .noCaption = L"Hay\u0131r"});
   m_service.showMessage({});
   EXPECT_EQ(L"Tamam", onScreen().PrimaryButtonText());

   m_service.askQuestion({}, {});
   EXPECT_EQ(L"Evet", onScreen().PrimaryButtonText());
   EXPECT_EQ(L"Hay\u0131r", onScreen().CloseButtonText());

   m_service.askChoice({}, {.primaryCaption = L"1", .secondaryCaption = L"2", .cancelCaption = L"3"}, {}, {});
   EXPECT_EQ(L"1", onScreen().PrimaryButtonText());
   EXPECT_EQ(L"2", onScreen().SecondaryButtonText());
   EXPECT_EQ(L"3", onScreen().CloseButtonText());
}

// ---------------------------------------------------------------------------------------
// One dialog at a time
// ---------------------------------------------------------------------------------------

TEST_F(DialogServiceTest, ANewDialogReplacesTheOpenOne)
{
   m_service.askQuestion({.title = L"old"}, log("yes"), log("no"));
   m_service.showMessage({.title = L"new"}, log("ok"));
   EXPECT_EQ(Log {"no"}, m_log);
   EXPECT_EQ(L"new", title().Text());

   onScreen().close(ContentDialogResult::Primary);
   EXPECT_EQ((Log {"no", "ok"}), m_log);
}

TEST_F(DialogServiceTest, ACallbackMayOpenTheNextDialog)
{
   m_service.showMessage({.title = L"1"}, [this] { m_service.showMessage({.title = L"2"}, log("2")); });
   onScreen().close(ContentDialogResult::Primary);
   ASSERT_TRUE(static_cast<bool>(onScreen()));
   EXPECT_EQ(L"2", title().Text());

   onScreen().close(ContentDialogResult::Primary);
   EXPECT_EQ(Log {"2"}, m_log);
}

// ---------------------------------------------------------------------------------------
// Look
// ---------------------------------------------------------------------------------------

struct SeverityCase
{
   DialogSeverity severity;
   std::uint32_t  color;
};

class DialogSeverityTest : public DialogServiceTest, public testing::WithParamInterface<SeverityCase> {};

TEST_P(DialogSeverityTest, TintsTheIcon)
{
   m_service.configure({.accentColor = 0xFF010203});
   m_service.showMessage({.severity = GetParam().severity});

   EXPECT_EQ(GetParam().color, colorOf(icon().Foreground()));
   EXPECT_EQ(1u, icon().Glyph().size());
}

INSTANTIATE_TEST_CASE_P(Severities, DialogSeverityTest, testing::Values(
   SeverityCase {DialogSeverity::Information, 0xFF010203},
   SeverityCase {DialogSeverity::Success, 0xFF010203},
   SeverityCase {DialogSeverity::Warning, 0xFFE9B765},
   SeverityCase {DialogSeverity::Error, 0xFFFF6F6B},
   SeverityCase {DialogSeverity::Question, 0xFFFFD589}), );

TEST_F(DialogServiceTest, EverySeverityHasItsOwnGlyph)
{
   std::set<std::wstring> glyphs;
   for (const DialogSeverity severity : {DialogSeverity::Information, DialogSeverity::Success, DialogSeverity::Warning, DialogSeverity::Error, DialogSeverity::Question}) {
      m_service.showMessage({.severity = severity});
      glyphs.emplace(icon().Glyph());
   }

   EXPECT_EQ(5u, glyphs.size());
}

TEST_F(DialogServiceTest, ChromeColorsIncludeTheAlphaChannel)
{
   m_service.configure({.accentColor = 0x80112233, .bodyColor = 0x01FEDCBA});
   m_service.showMessage({});

   EXPECT_EQ(0x80112233u, colorOf(title().Foreground()));
   EXPECT_EQ(0x01FEDCBAu, colorOf(body().Foreground()));
}

TEST_F(DialogServiceTest, TheHostStyleIsAppliedWhenItExists)
{
   const Style style;
   Application::Current().Resources().Insert(winrt::box_value(winrt::hstring {L"Mine"}), style);

   m_service.configure({.styleKey = L"Mine"});
   m_service.showMessage({});
   EXPECT_EQ(style, onScreen().Style());

   m_service.configure({.styleKey = L"Missing"});
   m_service.showMessage({});
   EXPECT_FALSE(static_cast<bool>(onScreen().Style()));
}

// ---------------------------------------------------------------------------------------
// Localized shortcut (the localization stub echoes its keys)
// ---------------------------------------------------------------------------------------

TEST_F(DialogServiceTest, TheLocalizedShortcutLooksUpBothTexts)
{
   ayzit::GUI::showLocalizedMessage(m_service, L"SomeTitle", L"SomeBody", DialogSeverity::Error);

   EXPECT_EQ(L"SomeTitle", title().Text());
   EXPECT_EQ(L"SomeBody", body().Text());
   EXPECT_EQ(0xFFFF6F6Bu, colorOf(icon().Foreground()));
}
