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

#include "OAboutDialog.hpp"
#include "OSettingsDialog.hpp"

using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using ayzit::GUI::About::OAboutDialog;
using ayzit::GUI::Settings::OSettingsDialog;
using ayzit::Localization::Language;
using ayzit::Settings::SettingsApplyResult;
using ayzit::Settings::SettingsState;
using winrt::Microsoft::UI::Dispatching::DispatcherQueue;

namespace
{
   // Every element of a type below a root, in document order.
   template <typename Element>
   void collect(const DependencyObject& root, std::vector<Element>& found)
   {
      if (const auto match = root.try_as<Element>())
         found.push_back(match);
      if (const auto panel = root.try_as<Panel>())
         for (const UIElement& child : panel.Children())
            collect(child, found);
   }

   template <typename Element>
   std::vector<Element> all(const DependencyObject& root)
   {
      std::vector<Element> found;
      collect(root, found);
      return found;
   }

   std::vector<std::wstring> texts(const DependencyObject& root)
   {
      std::vector<std::wstring> result;
      for (const TextBlock& block : all<TextBlock>(root))
         result.emplace_back(block.Text());
      return result;
   }

   class FakePresenter final : public ayzit::Settings::ISettingsPresenter
   {
      public:
         const std::wstring& getName(void) const override { return m_name; }
         void                setName(const std::wstring& name) override { m_name = name; }
         std::uint64_t       getId(void) const override { return 1; }

         SettingsState currentState(void) const override { return current; }
         SettingsState defaultState(void) const override { return {}; }

         SettingsApplyResult apply(const SettingsState& state) override
         {
            applied.push_back(state);
            return {.languageChanged = true};
         }

         SettingsState              current;
         std::vector<SettingsState> applied;

      private:
         std::wstring m_name;
   };

   class AppDialogTest : public testing::Test
   {
      protected:
         void TearDown() override
         {
            if (onScreen())
               onScreen().Hide();
            DispatcherQueue::runPending();
            Application::Current().Resources().entries().clear();
         }

         static ContentDialog onScreen(void) { return ContentDialog::current(); }

         XamlRoot m_root;
   };

   class AboutDialogTest : public AppDialogTest
   {
      protected:
         void show(void)
         {
            m_dialog.show(m_root, {[this] { m_log.push_back("source"); }, [this] { m_log.push_back("homepage"); }});
         }

         OAboutDialog             m_dialog;
         std::vector<std::string> m_log;
   };

   class SettingsDialogTest : public AppDialogTest
   {
      protected:
         void show(void)
         {
            m_dialog.show(m_root, {[this](const SettingsApplyResult& result) { m_results.push_back(result); }});
         }

         static ComboBox                  language(void) { return all<ComboBox>(onScreen().Content()).front(); }
         static std::vector<ToggleSwitch> toggles(void) { return all<ToggleSwitch>(onScreen().Content()); }

         void save(void) const
         {
            onScreen().close(ContentDialogResult::Primary);
            DispatcherQueue::runPending();
         }

         FakePresenter                    m_presenter;
         OSettingsDialog                  m_dialog {m_presenter};
         std::vector<SettingsApplyResult> m_results;
   };
}

// ---------------------------------------------------------------------------------------
// About (the localization stub echoes the resource keys)
// ---------------------------------------------------------------------------------------

TEST_F(AboutDialogTest, ShowsIdentityVersionAndCopyright)
{
   show();

   EXPECT_EQ(std::vector<std::wstring> {L"AboutTitle"}, texts(onScreen().Title()));
   EXPECT_EQ((std::vector<std::wstring> {L"AboutAppName", L"AboutTagline", L"AboutDescription", L"AboutVersion", L"AboutCopyright"}), texts(onScreen().Content()));
   EXPECT_EQ(1u, all<Image>(onScreen().Content()).size());
   EXPECT_EQ(L"AboutSourceCode", onScreen().PrimaryButtonText());
   EXPECT_EQ(L"AboutHomepage", onScreen().SecondaryButtonText());
   EXPECT_EQ(L"CommonClose", onScreen().CloseButtonText());
}

struct AboutCase
{
   ContentDialogResult      result;
   std::vector<std::string> log;
};

class AboutAnswerTest : public AboutDialogTest, public testing::WithParamInterface<AboutCase> {};

// The action waits for the dialog to be gone: a failed link opens an error dialog, and WinUI
// refuses a second one while the first is still closing.
TEST_P(AboutAnswerTest, RunsTheChosenActionAfterClosing)
{
   show();
   onScreen().close(GetParam().result);
   EXPECT_TRUE(m_log.empty());
   DispatcherQueue::runPending();

   EXPECT_EQ(GetParam().log, m_log);
}

INSTANTIATE_TEST_CASE_P(Results, AboutAnswerTest, testing::Values(
   AboutCase {ContentDialogResult::Primary, {"source"}},
   AboutCase {ContentDialogResult::Secondary, {"homepage"}},
   AboutCase {ContentDialogResult::None, {}}), );

TEST_F(AboutDialogTest, ASecondRequestWhileOpenIsIgnoredButReopeningWorks)
{
   show();
   const ContentDialog first {onScreen()};
   show();
   EXPECT_EQ(first, onScreen());

   first.close(ContentDialogResult::None);
   show();
   EXPECT_TRUE(static_cast<bool>(onScreen()));
   EXPECT_FALSE(first == onScreen());
}

TEST_F(AboutDialogTest, MissingCallbacksAreHarmless)
{
   m_dialog.show(m_root, {});
   onScreen().close(ContentDialogResult::Primary);

   EXPECT_EQ(0u, DispatcherQueue::pendingCount());
}

TEST_F(AboutDialogTest, WearsThePanelStyleAndBrushes)
{
   const Style style;
   Application::Current().Resources().Insert(winrt::box_value(winrt::hstring {L"AyzitPanelDialogStyle"}), style);
   show();

   EXPECT_EQ(style, onScreen().Style());
   EXPECT_TRUE(onScreen().Resources().entries().contains(L"ContentDialogBackground"));
}

// ---------------------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------------------

struct ComboCase
{
   std::optional<Language> language;
   std::int32_t            index;
};

class SettingsLanguageTest : public SettingsDialogTest, public testing::WithParamInterface<ComboCase> {};

TEST_P(SettingsLanguageTest, RoundTripsThroughTheCombo)
{
   m_presenter.current.language = GetParam().language;
   show();
   EXPECT_EQ(GetParam().index, language().SelectedIndex());
   save();

   ASSERT_EQ(1u, m_presenter.applied.size());
   EXPECT_EQ(GetParam().language, m_presenter.applied.front().language);
}

INSTANTIATE_TEST_CASE_P(Languages, SettingsLanguageTest, testing::Values(
   ComboCase {std::nullopt, 0}, ComboCase {Language::Turkish, 1}, ComboCase {Language::English, 2}), );

TEST_F(SettingsDialogTest, OffersThreeLanguagesAndSixSwitches)
{
   show();

   ASSERT_EQ(3u, language().Items().Size());
   EXPECT_EQ(L"SettingsLangAuto", winrt::unbox_value<winrt::hstring>(language().Items().GetAt(0).Content()));
   EXPECT_EQ(L"SettingsLangTurkish", winrt::unbox_value<winrt::hstring>(language().Items().GetAt(1).Content()));
   EXPECT_EQ(L"SettingsLangEnglish", winrt::unbox_value<winrt::hstring>(language().Items().GetAt(2).Content()));
   EXPECT_EQ(6u, toggles().size());
}

// One switch at a time, so two crossed wires cannot cancel out.
class SettingsToggleTest : public SettingsDialogTest, public testing::WithParamInterface<int> {};

TEST_P(SettingsToggleTest, EachSwitchControlsItsOwnSetting)
{
   constexpr bool SettingsState::* k_fields[] {&SettingsState::alwaysOnTop, &SettingsState::fileTypesRegistered, &SettingsState::convertVerbRegistered,
                                               &SettingsState::showFps, &SettingsState::showModelInfo, &SettingsState::vsync};
   for (const auto field : k_fields)
      m_presenter.current.*field = false;
   show();
   toggles()[GetParam()].IsOn(true);
   save();

   ASSERT_EQ(1u, m_presenter.applied.size());
   for (int i {0}; i < 6; ++i)
      EXPECT_EQ(i == GetParam(), m_presenter.applied.front().*k_fields[i]) << i;
}

INSTANTIATE_TEST_CASE_P(Switches, SettingsToggleTest, testing::Range(0, 6), );

TEST_F(SettingsDialogTest, OpensWithTheCurrentState)
{
   m_presenter.current = {.alwaysOnTop = true, .fileTypesRegistered = false, .convertVerbRegistered = true, .showFps = false, .showModelInfo = true, .vsync = true};
   show();

   std::vector<bool> shown;
   for (const ToggleSwitch& toggle : toggles())
      shown.push_back(toggle.IsOn());
   EXPECT_EQ((std::vector<bool> {true, false, true, false, true, true}), shown);
}

TEST_F(SettingsDialogTest, SavingReportsTheResultOnceTheDialogIsGone)
{
   show();
   onScreen().close(ContentDialogResult::Primary);
   EXPECT_TRUE(m_presenter.applied.empty());
   DispatcherQueue::runPending();

   ASSERT_EQ(1u, m_results.size());
   EXPECT_TRUE(m_results.front().languageChanged);
}

TEST_F(SettingsDialogTest, CancellingAppliesNothing)
{
   show();
   toggles()[0].IsOn(true);
   onScreen().close(ContentDialogResult::None);
   DispatcherQueue::runPending();

   EXPECT_TRUE(m_presenter.applied.empty());
   EXPECT_TRUE(m_results.empty());
}

TEST_F(SettingsDialogTest, DefaultsReloadsTheControlsAndKeepsTheDialogOpen)
{
   m_presenter.current = {.language = Language::Turkish, .alwaysOnTop = true, .fileTypesRegistered = false, .vsync = true};
   show();
   const ContentDialogButtonClickEventArgs args;
   onScreen().raiseSecondaryButtonClick(onScreen(), args);

   EXPECT_TRUE(args.Cancel());
   EXPECT_TRUE(static_cast<bool>(onScreen()));
   EXPECT_EQ(0, language().SelectedIndex());
   EXPECT_FALSE(toggles()[0].IsOn());
   EXPECT_TRUE(toggles()[1].IsOn());
   EXPECT_TRUE(m_presenter.applied.empty());   // nothing is stored before Save
}

TEST_F(SettingsDialogTest, ASecondRequestWhileOpenIsIgnored)
{
   show();
   const ContentDialog first {onScreen()};
   show();

   EXPECT_EQ(first, onScreen());
}

// Another dialog on the same root makes ShowAsync throw. The Options button must survive that.
TEST_F(SettingsDialogTest, ABlockedShowRecovers)
{
   const ContentDialog other;
   const auto          pending = other.ShowAsync();
   show();
   EXPECT_EQ(other, onScreen());
   other.close(ContentDialogResult::None);

   show();
   EXPECT_TRUE(static_cast<bool>(onScreen()));
}
