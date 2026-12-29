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
#include "OSettingsPresenter.hpp"
#include "framework/Core/Object/ObjectIdentity.hpp"
#include "support/ObjectContract.hpp"
#include "support/TemporaryDirectory.hpp"

using namespace ayzit::Settings;
using ayzit::Localization::Language;

namespace
{
   // Remembers the reconcile requests instead of touching the shell.
   class FakeIntegration final : public ayzit::Shell::IShellIntegration
   {
      public:
         const std::wstring& getName(void) const override { return m_identity.name(); }
         void setName(const std::wstring& name) override { m_identity.setName(name); }
         std::uint64_t getId(void) const override { return m_identity.id(); }

         void install(void) override { m_log.push_back("install"); }
         void uninstall(void) override { m_log.push_back("uninstall"); }
         void applyFileTypes(bool on) override { m_log.push_back(on ? "types on" : "types off"); }
         void applyConvertVerb(bool on) override { m_log.push_back(on ? "verb on" : "verb off"); }

         std::vector<std::string> m_log;

      private:
         anka::Core::Object::ObjectIdentity m_identity {L"FakeIntegration"};
   };

   // The real settings on a temporary folder: the presenter's file round trip is part of what
   // is worth checking, and nothing leaves the folder.
   class SettingsPresenterTest : public testing::Test
   {
      protected:
         ayzit::Tests::TemporaryDirectory m_directory;
         OAyzitSettings                   m_settings {L"settings", m_directory.path()};
         FakeIntegration                  m_integration;
         OSettingsPresenter               m_presenter {m_settings, m_integration};
   };

   // Every field differs from its default.
   SettingsState allChanged(void)
   {
      return {.language = Language::Turkish, .alwaysOnTop = true, .fileTypesRegistered = false, .convertVerbRegistered = false,
              .showFps = false, .showModelInfo = false, .vsync = true};
   }

   void expectEqual(const SettingsState& expected, const SettingsState& actual)
   {
      EXPECT_EQ(expected.language, actual.language);
      EXPECT_EQ(expected.alwaysOnTop, actual.alwaysOnTop);
      EXPECT_EQ(expected.fileTypesRegistered, actual.fileTypesRegistered);
      EXPECT_EQ(expected.convertVerbRegistered, actual.convertVerbRegistered);
      EXPECT_EQ(expected.showFps, actual.showFps);
      EXPECT_EQ(expected.showModelInfo, actual.showModelInfo);
      EXPECT_EQ(expected.vsync, actual.vsync);
   }
}

TEST_F(SettingsPresenterTest, HonoursTheObjectContract)
{
   EXPECT_EQ(L"SettingsPresenterObject", m_presenter.getName());
   ayzit::Tests::expectObjectContract(m_presenter);
}

// The dialog's "Defaults" button and a first-run ini must agree on every value.
TEST_F(SettingsPresenterTest, DefaultStateMatchesAFreshSettingsFile)
{
   ASSERT_TRUE(m_settings.load());

   expectEqual(m_presenter.defaultState(), m_presenter.currentState());
   expectEqual(SettingsState {}, m_presenter.defaultState());
}

TEST_F(SettingsPresenterTest, CurrentStateMirrorsTheSettings)
{
   m_settings.setLanguage(Language::English);
   m_settings.setAlwaysOnTopEnabled(true);
   m_settings.setShowFpsEnabled(false);

   const SettingsState state {m_presenter.currentState()};
   EXPECT_EQ(Language::English, state.language);
   EXPECT_TRUE(state.alwaysOnTop);
   EXPECT_FALSE(state.showFps);
}

TEST_F(SettingsPresenterTest, ApplyPersistsTheWholeSnapshot)
{
   m_presenter.apply(allChanged());
   expectEqual(allChanged(), m_presenter.currentState());

   OAyzitSettings reloaded {L"reloaded", m_directory.path()};
   ASSERT_TRUE(reloaded.load());
   expectEqual(allChanged(), OSettingsPresenter {reloaded, m_integration}.currentState());
}

TEST_F(SettingsPresenterTest, ApplyReconcilesTheShell)
{
   m_presenter.apply({.fileTypesRegistered = false, .convertVerbRegistered = true});

   EXPECT_EQ((std::vector<std::string> {"types off", "verb on"}), m_integration.m_log);
}

TEST_F(SettingsPresenterTest, ApplyReportsTheLiveToggles)
{
   const SettingsApplyResult result {m_presenter.apply(allChanged())};

   EXPECT_TRUE(result.languageChanged);
   EXPECT_TRUE(result.alwaysOnTop);
   EXPECT_FALSE(result.showFps);
   EXPECT_FALSE(result.showModelInfo);
   EXPECT_TRUE(result.vsync);
}

// Only a real change of language earns the restart prompt.
TEST_F(SettingsPresenterTest, LanguageChangeIsReportedOnlyWhenItDiffers)
{
   EXPECT_FALSE(m_presenter.apply({}).languageChanged);
   EXPECT_TRUE(m_presenter.apply({.language = Language::Turkish}).languageChanged);
   EXPECT_FALSE(m_presenter.apply({.language = Language::Turkish}).languageChanged);
   EXPECT_TRUE(m_presenter.apply({.language = Language::English}).languageChanged);
   EXPECT_TRUE(m_presenter.apply({}).languageChanged);   // back to "follow the system"
}

// Another window may have written keys since this process loaded: saving the dialog must not
// overwrite them with stale values.
TEST_F(SettingsPresenterTest, ApplyKeepsWhatAnotherInstanceWrote)
{
   ASSERT_TRUE(m_settings.load());
   OAyzitSettings other {L"other", m_directory.path()};
   ASSERT_TRUE(other.load());
   other.setConvertFormat(L"obj");

   m_presenter.apply({});
   EXPECT_EQ(L"obj", m_settings.getConvertFormat());
}

TEST(SettingsStateTest, ApplyResultDefaultsMatchTheStateDefaults)
{
   const SettingsState       state;
   const SettingsApplyResult result;

   EXPECT_FALSE(result.languageChanged);
   EXPECT_EQ(state.alwaysOnTop, result.alwaysOnTop);
   EXPECT_EQ(state.showFps, result.showFps);
   EXPECT_EQ(state.showModelInfo, result.showModelInfo);
   EXPECT_EQ(state.vsync, result.vsync);
}
