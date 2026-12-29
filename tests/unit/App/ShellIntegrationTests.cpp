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
#include "ModelFormats.hpp"
#include "OShellIntegration.hpp"
#include "framework/System/Process/ExecutablePath.hpp"
#include "support/FakeShellRegistrar.hpp"
#include "support/ObjectContract.hpp"

#include <cwctype>
#include <set>

using anka::System::Shell::AssociationSpec;
using anka::System::Shell::RegistryScope;
using anka::System::Shell::VerbSpec;
using ayzit::Shell::OShellIntegration;
using ayzit::Tests::FakeShellRegistrar;

namespace
{
   using Log        = std::vector<std::string>;
   using Extensions = std::vector<std::wstring>;

   std::wstring exePath(void) { return anka::System::Process::executablePath().wstring(); }

   bool contains(const Extensions& extensions, const std::wstring& wanted)
   {
      return std::find(extensions.begin(), extensions.end(), wanted) != extensions.end();
   }

   class ShellIntegrationTest : public testing::Test
   {
      protected:
         FakeShellRegistrar m_registrar;
         OShellIntegration  m_integration {m_registrar};
   };
}

// ---------------------------------------------------------------------------------------
// Supported formats
// ---------------------------------------------------------------------------------------

TEST(ModelFormatsTest, KnowsTheCommonFormats)
{
   const Extensions extensions {ayzit::Formats::supportedModelExtensions()};

   for (const wchar_t* wanted : {L".fbx", L".gltf", L".glb", L".obj", L".dae", L".stl", L".ply", L".3ds", L".blend", L".x"})
      EXPECT_TRUE(contains(extensions, wanted)) << testing::PrintToString(std::wstring {wanted});
}

TEST(ModelFormatsTest, ExtensionsAreDottedLowerCaseAndUnique)
{
   const Extensions extensions {ayzit::Formats::supportedModelExtensions()};
   EXPECT_EQ(extensions.size(), std::set<std::wstring>(extensions.begin(), extensions.end()).size());

   for (const std::wstring& extension : extensions) {
      ASSERT_GE(extension.size(), 2u);
      EXPECT_EQ(L'.', extension.front());
      EXPECT_TRUE(std::none_of(extension.begin(), extension.end(), [](wchar_t c) { return std::iswupper(c) != 0; }));
   }
}

// A viewer must not seize every XML or camera-raw file of the system.
TEST(ModelFormatsTest, ShellListIsTheFullListMinusGenericExtensions)
{
   Extensions expected {ayzit::Formats::supportedModelExtensions()};
   std::erase_if(expected, [](const std::wstring& e) { return e == L".xml" || e == L".raw"; });

   EXPECT_EQ(expected, ayzit::Formats::shellRegisterableExtensions());
   EXPECT_FALSE(contains(expected, L".xml"));
   EXPECT_TRUE(contains(expected, L".fbx"));
}

// ---------------------------------------------------------------------------------------
// Shell descriptions
// ---------------------------------------------------------------------------------------

TEST(AyzitShellTest, OpenWithSpecPointsAtThisExecutable)
{
   const AssociationSpec spec {ayzit::Shell::makeOpenWithSpec()};

   EXPECT_EQ(L"Ayzit", spec.applicationName);
   EXPECT_EQ(L"Ayzit.Model", spec.progId);
   EXPECT_EQ(L"Ayzit Model", spec.friendlyName);
   EXPECT_EQ(L"\"" + exePath() + L"\" \"%1\"", spec.openCommand);
   EXPECT_EQ(exePath() + L",0", spec.iconResource);
}

TEST(AyzitShellTest, ConvertVerbSpecAddsTheConvertFlag)
{
   const VerbSpec spec {ayzit::Shell::makeConvertVerbSpec()};

   EXPECT_EQ(L"Ayzit.Convert", spec.verbId);
   EXPECT_EQ(L"\"" + exePath() + L"\" --convert \"%1\"", spec.command);
   EXPECT_EQ(exePath() + L",0", spec.iconResource);
}

// The visible texts come from the resources (the stub echoes the requested key).
TEST(AyzitShellTest, TextsAreLocalized)
{
   EXPECT_EQ(L"ShellAppDescription", ayzit::Shell::makeOpenWithSpec().applicationDescription);
   EXPECT_EQ(L"ShellConvertVerb", ayzit::Shell::makeConvertVerbSpec().caption);
}

// HKCU on purpose: registering needs no administrator rights.
TEST(AyzitShellTest, BothSpecsArePerUserAndCoverTheShellFormats)
{
   const Extensions extensions {ayzit::Formats::shellRegisterableExtensions()};

   EXPECT_EQ(RegistryScope::CurrentUser, ayzit::Shell::makeOpenWithSpec().scope);
   EXPECT_EQ(RegistryScope::CurrentUser, ayzit::Shell::makeConvertVerbSpec().scope);
   EXPECT_EQ(extensions, ayzit::Shell::makeOpenWithSpec().extensions);
   EXPECT_EQ(extensions, ayzit::Shell::makeConvertVerbSpec().extensions);
}

// ---------------------------------------------------------------------------------------
// Integration: reconcile rules
// ---------------------------------------------------------------------------------------

TEST_F(ShellIntegrationTest, HonoursTheObjectContract)
{
   EXPECT_EQ(L"ShellIntegrationObject", m_integration.getName());
   ayzit::Tests::expectObjectContract(m_integration);
}

TEST_F(ShellIntegrationTest, ConstructionWritesNothing)
{
   EXPECT_TRUE(m_registrar.m_log.empty());
}

TEST_F(ShellIntegrationTest, InstallAddsBothFootprints)
{
   m_integration.install();

   EXPECT_EQ((Log {"+open", "+verb"}), m_registrar.m_log);
   EXPECT_EQ(L"Ayzit.Model", m_registrar.m_associations.front().progId);
   EXPECT_EQ(L"Ayzit.Convert", m_registrar.m_verbs.front().verbId);
}

// An older build may have written the verb machine-wide, so both hives are cleaned.
TEST_F(ShellIntegrationTest, UninstallClearsTheVerbInBothHives)
{
   m_integration.uninstall();

   EXPECT_EQ((Log {"-verb", "-verb", "-open"}), m_registrar.m_log);
   EXPECT_EQ(RegistryScope::CurrentUser, m_registrar.m_verbs[0].scope);
   EXPECT_EQ(RegistryScope::LocalMachine, m_registrar.m_verbs[1].scope);
}

struct ReconcileCase
{
   bool wanted;    // what the setting asks for
   bool exists;    // an entry is present, possibly a stale one
   bool current;   // the entry matches this executable and language
   Log  expected;  // "+" writes, "-" removes, empty = the registry is not touched
};

class ReconcileTest : public ShellIntegrationTest, public testing::WithParamInterface<ReconcileCase> {};

TEST_P(ReconcileTest, FileTypes)
{
   m_registrar.m_openRegistered = GetParam().exists;
   m_registrar.m_openCurrent    = GetParam().current;
   m_integration.applyFileTypes(GetParam().wanted);

   Log expected {GetParam().expected};
   for (std::string& call : expected)
      call += "open";
   EXPECT_EQ(expected, m_registrar.m_log);
}

TEST_P(ReconcileTest, ConvertVerb)
{
   m_registrar.m_verbPresent = GetParam().exists;
   m_registrar.m_verbCurrent = GetParam().current;
   m_integration.applyConvertVerb(GetParam().wanted);

   Log expected {GetParam().expected};
   for (std::string& call : expected)
      call += "verb";
   EXPECT_EQ(expected, m_registrar.m_log);
}

INSTANTIATE_TEST_CASE_P(States, ReconcileTest, testing::Values(
   ReconcileCase {true, false, false, {"+"}},    // first launch
   ReconcileCase {true, true, false, {"+"}},     // moved executable or switched language: heal
   ReconcileCase {true, true, true, {}},         // steady state: silent
   ReconcileCase {false, true, true, {"-"}},
   ReconcileCase {false, true, false, {"-"}},    // a stale entry is removed too
   ReconcileCase {false, false, false, {}}), );

TEST_F(ShellIntegrationTest, TheTwoFootprintsAreIndependent)
{
   m_integration.applyFileTypes(true);
   EXPECT_TRUE(m_registrar.m_verbs.empty());

   m_integration.applyConvertVerb(true);
   EXPECT_EQ(1u, m_registrar.m_associations.size());
}
