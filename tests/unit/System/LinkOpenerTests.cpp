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
#include "framework/System/Shell/OLinkOpener.hpp"
#include "support/ObjectContract.hpp"
#include "support/win32/FakeShell.hpp"

using anka::System::Shell::OLinkOpener;
using ayzit::Tests::FakeShell;

namespace
{
   class LinkOpenerTest : public testing::Test
   {
      protected:
         void SetUp() override { FakeShell::reset(); }
         void TearDown() override { FakeShell::reset(); }

         FakeShell&   m_shell {FakeShell::instance()};
         OLinkOpener& m_opener {OLinkOpener::getInstance()};
   };
}

TEST_F(LinkOpenerTest, HonoursTheObjectContract)
{
   EXPECT_EQ(L"LinkOpenerObject", m_opener.getName());
   ayzit::Tests::expectObjectContract(m_opener);
}

TEST_F(LinkOpenerTest, HandsWebAddressesToTheShellVerbatim)
{
   const std::vector<std::wstring> urls {L"http://a.b", L"https://a.b/c?d=e&f=%20#g", ayzit::Links::homepage, ayzit::Links::repository};
   for (const std::wstring& url : urls)
      EXPECT_TRUE(m_opener.openWebLink(url));

   EXPECT_EQ(urls, m_shell.opened);
}

// ShellExecute reports success only with a value ABOVE 32.
TEST_F(LinkOpenerTest, ReportsTheShellsVerdict)
{
   for (const auto& [code, success] : std::initializer_list<std::pair<INT_PTR, bool>> {{0, false}, {2, false}, {31, false}, {32, false}, {33, true}, {42, true}}) {
      m_shell.executeResult = code;
      EXPECT_EQ(success, m_opener.openWebLink(L"https://a.b")) << code;
   }
}

// The whitelist keeps this a browser call: nothing else may ever reach the shell, which would
// happily run a program.
class RefusedLinkTest : public LinkOpenerTest, public testing::WithParamInterface<const wchar_t*> {};

TEST_P(RefusedLinkTest, NeverReachesTheShell)
{
   EXPECT_FALSE(m_opener.openWebLink(GetParam()));
   EXPECT_TRUE(m_shell.opened.empty());
}

INSTANTIATE_TEST_CASE_P(Links, RefusedLinkTest, testing::Values(
   L"", L"http", L"http:", L"http:/", L"https:/a", L" https://a.b", L"ftp://a.b", L"file:///C:/Windows/notepad.exe",
   L"C:\\Windows\\notepad.exe", L"notepad", L"javascript:alert(1)", L"mailto:a@b.c", L"www.a.b", L"ms-settings:", L"\\\\server\\x.exe"), );
