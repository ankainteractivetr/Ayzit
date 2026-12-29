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

#include "framework/Core/IO/Folder/KnownFolders.hpp"

namespace fs = std::filesystem;
namespace KnownFolders = anka::Core::IO::KnownFolders;

// The real shell folders are queried but nothing is left in the user's area: the creation
// tests work below %LOCALAPPDATA%\Temp and clean up after themselves.

namespace
{
   std::wstring uniqueName(void)
   {
      return L"Temp\\AyzitKnownFolders_" + std::to_wstring(GetCurrentProcessId());
   }
}

TEST(KnownFoldersTest, DesktopAndLocalAppDataExist)
{
   EXPECT_TRUE(fs::is_directory(KnownFolders::desktop()));
   EXPECT_TRUE(fs::is_directory(KnownFolders::localAppData()));
}

TEST(KnownFoldersTest, PathsAreAbsoluteAndStable)
{
   EXPECT_TRUE(KnownFolders::desktop().is_absolute());
   EXPECT_TRUE(KnownFolders::localAppData().is_absolute());
   EXPECT_EQ(KnownFolders::desktop().wstring(), KnownFolders::desktop().wstring());
}

TEST(KnownFoldersTest, ApplicationDataIsCreatedOnFirstUse)
{
   const std::wstring name {uniqueName()};
   const fs::path     folder {KnownFolders::applicationData(name)};

   EXPECT_EQ((KnownFolders::localAppData() / name).wstring(), folder.wstring());
   EXPECT_TRUE(fs::is_directory(folder));
   EXPECT_EQ(folder.wstring(), KnownFolders::applicationData(name).wstring());   // a second call is harmless

   std::error_code ignored;
   fs::remove_all(folder, ignored);
}

TEST(KnownFoldersTest, InvalidApplicationNameYieldsAnEmptyPath)
{
   EXPECT_TRUE(KnownFolders::applicationData(L"Temp\\gecersiz<>|?").empty());
}

// A FILE already has that name, so no folder can be made: expect an empty path, no throw.
TEST(KnownFoldersTest, NameTakenByAFileYieldsAnEmptyPath)
{
   const std::wstring name {uniqueName() + L"_dosya"};
   const fs::path     file {KnownFolders::localAppData() / name};
   std::ofstream {file} << "x";

   EXPECT_TRUE(KnownFolders::applicationData(name + L"\\alt").empty());

   std::error_code ignored;
   fs::remove(file, ignored);
}
