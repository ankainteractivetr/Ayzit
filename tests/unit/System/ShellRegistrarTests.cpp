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

#include "AyzitShell.hpp"
#include "framework/System/Shell/OShellRegistrar.hpp"
#include "support/ObjectContract.hpp"
#include "support/RegistrySandbox.hpp"
#include "support/win32/FakeShell.hpp"

using namespace anka::System::Shell;
using ayzit::Tests::FakeShell;
using ayzit::Tests::RegistrySandbox;

namespace
{
   const std::wstring k_verbKey {L"Software\\Classes\\SystemFileAssociations\\.abc\\shell\\Demo.Convert"};

   // Real registry code against a redirected, private hive.
   class ShellRegistrarTest : public testing::Test
   {
      protected:
         void SetUp() override
         {
            FakeShell::reset();
            ASSERT_TRUE(m_sandbox.active());
         }

         static std::optional<std::wstring> user(const std::wstring& key, const std::wstring& name = {})
         {
            return RegistrySandbox::value(HKEY_CURRENT_USER, key, name);
         }

         static bool userKey(const std::wstring& key) { return RegistrySandbox::exists(HKEY_CURRENT_USER, key); }

         RegistrySandbox  m_sandbox;
         OShellRegistrar& m_registrar {OShellRegistrar::getInstance()};
         AssociationSpec  m_open {L"Demo", L"Describes it", L"Demo.Model", L"Demo Model", L"\"C:\\d e\\demo.exe\" \"%1\"", L"C:\\d e\\demo.exe,0", {L".ABC", L".def"}};
         VerbSpec         m_verb {L"Demo.Convert", L"Convert it", L"\"C:\\demo.exe\" --convert \"%1\"", L"C:\\demo.exe,0", {L".ABC", L".def"}, RegistryScope::CurrentUser};
   };
}

TEST_F(ShellRegistrarTest, HonoursTheObjectContract)
{
   EXPECT_EQ(L"ShellRegistrarObject", m_registrar.getName());
   ayzit::Tests::expectObjectContract(m_registrar);
}

// ---------------------------------------------------------------------------------------
// "Open with"
// ---------------------------------------------------------------------------------------

TEST_F(ShellRegistrarTest, RegisterWritesTheProgId)
{
   ASSERT_TRUE(m_registrar.registerOpenWith(m_open));

   EXPECT_EQ(m_open.friendlyName, user(L"Software\\Classes\\Demo.Model"));
   EXPECT_EQ(m_open.iconResource, user(L"Software\\Classes\\Demo.Model\\DefaultIcon"));
   EXPECT_EQ(m_open.openCommand, user(L"Software\\Classes\\Demo.Model\\shell\\open\\command"));
}

TEST_F(ShellRegistrarTest, RegisterListsTheApplicationForEveryExtension)
{
   ASSERT_TRUE(m_registrar.registerOpenWith(m_open));

   for (const std::wstring& extension : {std::wstring {L".abc"}, std::wstring {L".def"}}) {
      EXPECT_EQ(L"", user(L"Software\\Classes\\" + extension + L"\\OpenWithProgids", L"Demo.Model"));
      EXPECT_EQ(L"Demo.Model", user(L"Software\\Demo\\Capabilities\\FileAssociations", extension));
   }
}

TEST_F(ShellRegistrarTest, RegisterFillsTheDefaultAppsEntry)
{
   ASSERT_TRUE(m_registrar.registerOpenWith(m_open));

   EXPECT_EQ(L"Demo", user(L"Software\\Demo\\Capabilities", L"ApplicationName"));
   EXPECT_EQ(L"Describes it", user(L"Software\\Demo\\Capabilities", L"ApplicationDescription"));
   EXPECT_EQ(L"Software\\Demo\\Capabilities", user(L"Software\\RegisteredApplications", L"Demo"));
}

TEST_F(ShellRegistrarTest, QueriesFollowTheRegistration)
{
   EXPECT_FALSE(m_registrar.isOpenWithRegistered(m_open));
   EXPECT_FALSE(m_registrar.isOpenWithCurrent(m_open));

   ASSERT_TRUE(m_registrar.registerOpenWith(m_open));
   EXPECT_TRUE(m_registrar.isOpenWithRegistered(m_open));
   EXPECT_TRUE(m_registrar.isOpenWithCurrent(m_open));

   ASSERT_TRUE(m_registrar.unregisterOpenWith(m_open));
   EXPECT_FALSE(m_registrar.isOpenWithRegistered(m_open));
   EXPECT_FALSE(m_registrar.isOpenWithCurrent(m_open));
}

// A moved executable or a switched language makes the entry stale, though it still exists.
TEST_F(ShellRegistrarTest, AnyStaleFieldMakesTheAssociationNotCurrent)
{
   ASSERT_TRUE(m_registrar.registerOpenWith(m_open));

   for (std::wstring AssociationSpec::* field : {&AssociationSpec::openCommand, &AssociationSpec::iconResource, &AssociationSpec::applicationDescription}) {
      AssociationSpec changed {m_open};
      changed.*field += L"!";
      EXPECT_TRUE(m_registrar.isOpenWithRegistered(changed));
      EXPECT_FALSE(m_registrar.isOpenWithCurrent(changed));
   }
}

TEST_F(ShellRegistrarTest, RegisteringAgainOverwritesAndHeals)
{
   ASSERT_TRUE(m_registrar.registerOpenWith(m_open));
   m_open.openCommand = L"\"D:\\moved.exe\" \"%1\"";
   ASSERT_TRUE(m_registrar.registerOpenWith(m_open));

   EXPECT_TRUE(m_registrar.isOpenWithCurrent(m_open));
}

TEST_F(ShellRegistrarTest, UnregisterLeavesForeignEntriesAlone)
{
   RegistrySandbox::write(HKEY_CURRENT_USER, L"Software\\Classes\\.abc\\OpenWithProgids", L"Other.App", L"");
   RegistrySandbox::write(HKEY_CURRENT_USER, L"Software\\Demo", L"UserState", L"keep");
   ASSERT_TRUE(m_registrar.registerOpenWith(m_open));
   ASSERT_TRUE(m_registrar.unregisterOpenWith(m_open));

   EXPECT_TRUE(user(L"Software\\Classes\\.abc\\OpenWithProgids", L"Other.App").has_value());
   EXPECT_FALSE(user(L"Software\\Classes\\.abc\\OpenWithProgids", L"Demo.Model").has_value());
   EXPECT_EQ(L"keep", user(L"Software\\Demo", L"UserState"));
   EXPECT_FALSE(user(L"Software\\RegisteredApplications", L"Demo").has_value());
}

TEST_F(ShellRegistrarTest, UnregisteringNothingIsASuccess)
{
   EXPECT_TRUE(m_registrar.unregisterOpenWith(m_open));
   EXPECT_TRUE(m_registrar.unregisterVerb(m_verb));
}

TEST_F(ShellRegistrarTest, AnEmptyIconIsNotWritten)
{
   m_open.iconResource.clear();
   m_verb.iconResource.clear();
   ASSERT_TRUE(m_registrar.registerOpenWith(m_open));
   ASSERT_TRUE(m_registrar.registerVerb(m_verb));

   EXPECT_FALSE(userKey(L"Software\\Classes\\Demo.Model\\DefaultIcon"));
   EXPECT_FALSE(user(k_verbKey, L"Icon").has_value());
   EXPECT_TRUE(m_registrar.isOpenWithCurrent(m_open));
   EXPECT_TRUE(m_registrar.isVerbCurrent(m_verb));
}

// ---------------------------------------------------------------------------------------
// Context-menu verb
// ---------------------------------------------------------------------------------------

TEST_F(ShellRegistrarTest, VerbIsWrittenForEveryExtension)
{
   ASSERT_TRUE(m_registrar.registerVerb(m_verb));

   EXPECT_EQ(L"Convert it", user(k_verbKey));
   EXPECT_EQ(m_verb.iconResource, user(k_verbKey, L"Icon"));
   EXPECT_EQ(m_verb.command, user(k_verbKey + L"\\command"));
   EXPECT_TRUE(userKey(L"Software\\Classes\\SystemFileAssociations\\.def\\shell\\Demo.Convert\\command"));
}

// Without this value Explorer hides the verb for more than 15 selected files.
TEST_F(ShellRegistrarTest, VerbAcceptsLargeSelections)
{
   ASSERT_TRUE(m_registrar.registerVerb(m_verb));

   EXPECT_EQ(L"Player", user(k_verbKey, L"MultiSelectModel"));
}

struct VerbStaleCase
{
   std::wstring VerbSpec::* field;
   bool                     registered;   // isVerbRegistered compares the command only
};

class StaleVerbTest : public ShellRegistrarTest, public testing::WithParamInterface<VerbStaleCase> {};

TEST_P(StaleVerbTest, IsPresentButNotCurrent)
{
   ASSERT_TRUE(m_registrar.registerVerb(m_verb));
   EXPECT_TRUE(m_registrar.isVerbCurrent(m_verb));

   m_verb.*GetParam().field += L"!";
   EXPECT_TRUE(m_registrar.isVerbPresent(m_verb));
   EXPECT_FALSE(m_registrar.isVerbCurrent(m_verb));
   EXPECT_EQ(GetParam().registered, m_registrar.isVerbRegistered(m_verb));
}

INSTANTIATE_TEST_CASE_P(Fields, StaleVerbTest, testing::Values(
   VerbStaleCase {&VerbSpec::command, false},
   VerbStaleCase {&VerbSpec::caption, true},
   VerbStaleCase {&VerbSpec::iconResource, true}), );

TEST_F(ShellRegistrarTest, UnregisterVerbRemovesOnlyThatVerb)
{
   VerbSpec other {m_verb};
   other.verbId = L"Other.Verb";
   ASSERT_TRUE(m_registrar.registerVerb(m_verb));
   ASSERT_TRUE(m_registrar.registerVerb(other));
   ASSERT_TRUE(m_registrar.unregisterVerb(m_verb));

   EXPECT_FALSE(m_registrar.isVerbPresent(m_verb));
   EXPECT_FALSE(m_registrar.isVerbRegistered(m_verb));
   EXPECT_TRUE(m_registrar.isVerbCurrent(other));
}

TEST_F(ShellRegistrarTest, AVerbWithoutExtensionsIsNeverPresent)
{
   m_verb.extensions.clear();
   EXPECT_TRUE(m_registrar.registerVerb(m_verb));

   EXPECT_FALSE(m_registrar.isVerbPresent(m_verb));
   EXPECT_FALSE(m_registrar.isVerbRegistered(m_verb));
   EXPECT_FALSE(m_registrar.isVerbCurrent(m_verb));
}

// ---------------------------------------------------------------------------------------
// Scope, notification, the real specs
// ---------------------------------------------------------------------------------------

TEST_F(ShellRegistrarTest, ScopeSelectsTheHive)
{
   m_verb.scope = RegistryScope::LocalMachine;
   ASSERT_TRUE(m_registrar.registerVerb(m_verb));

   EXPECT_TRUE(RegistrySandbox::exists(HKEY_LOCAL_MACHINE, k_verbKey));
   EXPECT_FALSE(userKey(k_verbKey));
   EXPECT_TRUE(m_registrar.isVerbCurrent(m_verb));
}

TEST_F(ShellRegistrarTest, EveryWriteTellsExplorerExactlyOnce)
{
   const FakeShell& shell {FakeShell::instance()};
   m_registrar.registerOpenWith(m_open);
   m_registrar.registerVerb(m_verb);
   EXPECT_EQ(2, shell.changeNotifications);

   m_registrar.isOpenWithCurrent(m_open);
   m_registrar.isVerbCurrent(m_verb);
   EXPECT_EQ(2, shell.changeNotifications);   // queries stay silent

   m_registrar.unregisterVerb(m_verb);
   m_registrar.unregisterOpenWith(m_open);
   EXPECT_EQ(4, shell.changeNotifications);
}

TEST_F(ShellRegistrarTest, UnicodeSurvives)
{
   m_verb.caption = L"Ay\u0131z\u0131t ile d\u00F6n\u00FC\u015Ft\u00FCr";
   ASSERT_TRUE(m_registrar.registerVerb(m_verb));

   EXPECT_EQ(m_verb.caption, user(k_verbKey));
   EXPECT_TRUE(m_registrar.isVerbCurrent(m_verb));
}

// The specs the app really uses, for every supported extension.
TEST_F(ShellRegistrarTest, AyzitsOwnSpecsRoundTrip)
{
   const AssociationSpec open {ayzit::Shell::makeOpenWithSpec()};
   const VerbSpec        verb {ayzit::Shell::makeConvertVerbSpec()};
   ASSERT_TRUE(m_registrar.registerOpenWith(open));
   ASSERT_TRUE(m_registrar.registerVerb(verb));
   EXPECT_TRUE(m_registrar.isOpenWithCurrent(open));
   EXPECT_TRUE(m_registrar.isVerbCurrent(verb));

   EXPECT_TRUE(m_registrar.unregisterOpenWith(open));
   EXPECT_TRUE(m_registrar.unregisterVerb(verb));
   EXPECT_FALSE(m_registrar.isVerbPresent(verb));
}

// An executable in a very deep folder: if its command did not compare equal, every launch
// would register again and make Explorer refresh. 1024 characters was once the limit.
TEST_F(ShellRegistrarTest, LongCommandsAreRecognizedAsCurrent)
{
   for (const std::size_t length : {1'022u, 1'023u, 1'024u, 1'025u, 20'000u}) {
      m_verb.command = std::wstring(length, L'x');
      ASSERT_TRUE(m_registrar.registerVerb(m_verb));
      EXPECT_TRUE(m_registrar.isVerbCurrent(m_verb)) << length;
   }
}

TEST_F(ShellRegistrarTest, LongCommandsDifferingAtTheEndAreNotEqual)
{
   m_verb.command = std::wstring(2'000, L'x') + L"a";
   ASSERT_TRUE(m_registrar.registerVerb(m_verb));
   m_verb.command.back() = L'b';

   EXPECT_FALSE(m_registrar.isVerbRegistered(m_verb));
}
