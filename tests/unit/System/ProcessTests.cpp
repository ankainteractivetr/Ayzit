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

#include "AyzitPaths.hpp"
#include "AyzitShell.hpp"
#include "OAyzitSettings.hpp"
#include "framework/Core/IO/Folder/KnownFolders.hpp"
#include "framework/System/Process/ExecutablePath.hpp"
#include "support/TemporaryDirectory.hpp"
#include "support/win32/FakeProcess.hpp"
#include "support/win32/FakeShell.hpp"

using anka::System::Process::executableDirectory;
using anka::System::Process::executablePath;
using ayzit::Tests::FakeProcess;
using ayzit::Tests::FakeShell;
namespace KnownFolders = anka::Core::IO::KnownFolders;

namespace
{
   class ProcessTest : public testing::Test
   {
      protected:
         void TearDown() override
         {
            FakeProcess::reset();
            FakeShell::reset();
         }
   };
}

TEST_F(ProcessTest, FindsTheRunningExecutable)
{
   EXPECT_TRUE(executablePath().is_absolute());
   EXPECT_EQ(L"AyzitTests.exe", executablePath().filename().wstring());
   EXPECT_TRUE(std::filesystem::exists(executablePath()));
   EXPECT_EQ(executablePath().parent_path().wstring(), executableDirectory().wstring());
}

// The buffer starts at MAX_PATH and doubles. Sizes around each limit are the risky ones.
TEST_F(ProcessTest, VeryLongPathsAreNotTruncated)
{
   for (const std::size_t length : {std::size_t {258}, std::size_t {259}, std::size_t {260}, std::size_t {261}, std::size_t {519}, std::size_t {520}, std::size_t {30'000}}) {
      FakeProcess::instance().modulePath = L"C:\\" + std::wstring(length - 3, L'd');
      EXPECT_EQ(*FakeProcess::instance().modulePath, executablePath().wstring()) << length;
   }
}

// That path ends up in the Explorer verb, where a cut-off one would simply not start.
TEST_F(ProcessTest, TheShellCommandCarriesTheWholeLongPath)
{
   const std::wstring path {L"C:\\" + std::wstring(400, L'd') + L"\\Ayzit.exe"};
   FakeProcess::instance().modulePath = path;

   EXPECT_EQ(L"\"" + path + L"\" --convert \"%1\"", ayzit::Shell::makeConvertVerbSpec().command);
}

// ---------------------------------------------------------------------------------------
// When the shell cannot resolve its folders
// ---------------------------------------------------------------------------------------

TEST_F(ProcessTest, UnresolvableKnownFoldersAreEmpty)
{
   FakeShell::instance().knownFoldersFail = true;

   EXPECT_TRUE(KnownFolders::desktop().empty());
   EXPECT_TRUE(KnownFolders::localAppData().empty());
   EXPECT_TRUE(KnownFolders::applicationData(L"Ayzit").empty());
}

TEST_F(ProcessTest, UserDataFallsBackToTheExecutablesFolder)
{
   FakeShell::instance().knownFoldersFail = true;

   EXPECT_EQ(executableDirectory().wstring(), ayzit::Paths::userDataDirectory().wstring());
}

// The conversion output folder must never be empty, even without a Desktop.
TEST_F(ProcessTest, ConversionOutputFallsBackToTheUserDataFolder)
{
   FakeShell::instance().knownFoldersFail = true;
   const ayzit::Tests::TemporaryDirectory directory;
   const ayzit::Settings::OAyzitSettings  settings {L"s", directory.path()};

   EXPECT_EQ(executableDirectory().wstring(), settings.getConvertOutputDirectory());
}
