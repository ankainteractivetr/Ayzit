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

#include "framework/Core/RecentFiles/IRecentFilesTracker.hpp"
#include "framework/GUI/Menu/OMenuFactory.hpp"
#include "framework/GUI/Menu/ORecentFilesMenu.hpp"
#include "support/ObjectContract.hpp"

using namespace anka::GUI::Menu;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using winrt::Microsoft::UI::Xaml::UIElement;
using winrt::Microsoft::UI::Xaml::Visibility;

namespace
{
   // The tracker reduced to a list the test controls.
   class FakeTracker final : public anka::Core::RecentFiles::IRecentFilesTracker
   {
      public:
         const std::wstring& getName(void) const override { return m_name; }
         void                setName(const std::wstring& name) override { m_name = name; }
         std::uint64_t       getId(void) const override { return 1; }

         bool open(const std::wstring&) override { return true; }
         void record(const std::wstring& path) override { change([&] { paths.insert(paths.begin(), path); }); }
         bool revalidate(const std::wstring&) override { return true; }
         bool discard(const std::wstring&) override { return false; }
         std::size_t capacity(void) const override { return 10; }
         std::vector<std::wstring> files(void) const override { return paths; }
         void onChanged(anka::Core::RecentFiles::RecentFilesChangedCallback callback) override { m_changed = std::move(callback); }

         void change(const std::function<void()>& mutate)
         {
            mutate();
            if (m_changed)
               m_changed();
         }

         std::vector<std::wstring> paths;

      private:
         std::wstring                                         m_name;
         anka::Core::RecentFiles::RecentFilesChangedCallback m_changed;
   };

   class RecentFilesMenuTest : public testing::Test
   {
      protected:
         void SetUp() override
         {
            m_submenu.Items().Append(m_placeholder);
            m_menu.onOpenRequested([this](const std::wstring& path) { m_opened.push_back(path); });
         }

         MenuFlyoutItem entry(std::uint32_t index) const { return m_submenu.Items().GetAt(index + 1).as<MenuFlyoutItem>(); }

         FakeTracker               m_tracker;
         ORecentFilesMenu          m_menu {m_tracker};
         MenuFlyoutSubItem         m_submenu;
         MenuFlyoutItem            m_placeholder;
         std::vector<std::wstring> m_opened;
   };
}

// ---------------------------------------------------------------------------------------
// Menu factory
// ---------------------------------------------------------------------------------------

TEST(MenuFactoryTest, HonoursTheObjectContract)
{
   EXPECT_EQ(L"MenuFactoryObject", OMenuFactory::getInstance().getName());
   ayzit::Tests::expectObjectContract(OMenuFactory::getInstance());
}

TEST(MenuFactoryTest, BuildsOneEntryPerCommandInOrder)
{
   const std::vector<MenuCommand> commands {{.label = L"Open", .glyph = L"\uE8E5"}, menuSeparator(), {.label = L"Exit"}};
   const MenuFlyout               flyout {OMenuFactory::getInstance().createFlyout(commands)};

   ASSERT_EQ(3u, flyout.Items().Size());
   EXPECT_EQ(L"Open", flyout.Items().GetAt(0).as<MenuFlyoutItem>().Text());
   EXPECT_TRUE(static_cast<bool>(flyout.Items().GetAt(1).try_as<MenuFlyoutSeparator>()));
   EXPECT_EQ(L"Exit", flyout.Items().GetAt(2).as<MenuFlyoutItem>().Text());
}

TEST(MenuFactoryTest, OnlyCommandsWithAGlyphGetAnIcon)
{
   const std::vector<MenuCommand> commands {{.label = L"a", .glyph = L"\uE8E5"}, {.label = L"b"}};
   const MenuFlyout               flyout {OMenuFactory::getInstance().createFlyout(commands)};

   const FontIcon icon {flyout.Items().GetAt(0).as<MenuFlyoutItem>().Icon()};
   EXPECT_EQ(L"\uE8E5", icon.Glyph());
   EXPECT_EQ(L"Segoe MDL2 Assets", icon.FontFamily().Source());
   EXPECT_FALSE(static_cast<bool>(flyout.Items().GetAt(1).as<MenuFlyoutItem>().Icon()));
}

TEST(MenuFactoryTest, AClickRunsItsOwnAction)
{
   std::vector<int>  runs;
   MenuFlyout        flyout {nullptr};
   {
      const std::vector<MenuCommand> commands {{.label = L"a", .action = [&runs] { runs.push_back(1); }}, {.label = L"b", .action = [&runs] { runs.push_back(2); }}, {.label = L"c"}};
      flyout = OMenuFactory::getInstance().createFlyout(commands);
   }
   for (const std::uint32_t index : {1u, 0u, 2u, 1u})   // the third has no action: a silent no-op
      flyout.Items().GetAt(index).as<MenuFlyoutItem>().click();

   EXPECT_EQ((std::vector<int> {2, 1, 2}), runs);
}

TEST(MenuFactoryTest, AnEmptyListGivesAnEmptyFlyout)
{
   EXPECT_EQ(0u, OMenuFactory::getInstance().createFlyout({}).Items().Size());
}

TEST(MenuFactoryTest, AttachesTheContextMenu)
{
   const UIElement                target;
   const std::vector<MenuCommand> commands {{.label = L"Copy"}};
   OMenuFactory::getInstance().attachContextMenu(target, commands);

   EXPECT_EQ(L"Copy", target.ContextFlyout().Items().GetAt(0).as<MenuFlyoutItem>().Text());
}

TEST(MenuCommandTest, DefaultsToACommandAndTheHelperToASeparator)
{
   EXPECT_EQ(MenuItemKind::Command, MenuCommand {}.kind);
   EXPECT_EQ(MenuItemKind::Separator, menuSeparator().kind);
   EXPECT_TRUE(menuSeparator().label.empty());
}

// ---------------------------------------------------------------------------------------
// Recent files menu
// ---------------------------------------------------------------------------------------

TEST_F(RecentFilesMenuTest, HonoursTheObjectContract)
{
   EXPECT_EQ(L"RecentFilesMenuObject", m_menu.getName());
   ayzit::Tests::expectObjectContract(m_menu);
}

TEST_F(RecentFilesMenuTest, AnEmptyListShowsThePlaceholder)
{
   m_menu.attach(m_submenu);

   EXPECT_EQ(1u, m_submenu.Items().Size());
   EXPECT_EQ(Visibility::Visible, m_placeholder.Visibility());
}

TEST_F(RecentFilesMenuTest, EntriesShowTheNameAndCarryTheFullPath)
{
   m_tracker.paths = {L"C:\\models\\\u015Fahin.fbx", L"D:\\b.png"};
   m_menu.attach(m_submenu);

   ASSERT_EQ(3u, m_submenu.Items().Size());
   EXPECT_EQ(Visibility::Collapsed, m_placeholder.Visibility());
   EXPECT_EQ(L"\u015Fahin.fbx", entry(0).Text());
   EXPECT_EQ(L"C:\\models\\\u015Fahin.fbx", winrt::unbox_value<winrt::hstring>(ToolTipService::GetToolTip(entry(0))));
   EXPECT_EQ(L"b.png", entry(1).Text());
}

TEST_F(RecentFilesMenuTest, FollowsTheTracker)
{
   m_menu.attach(m_submenu);
   m_tracker.record(L"C:\\a.fbx");
   m_tracker.record(L"C:\\b.fbx");
   ASSERT_EQ(3u, m_submenu.Items().Size());
   EXPECT_EQ(L"b.fbx", entry(0).Text());

   m_tracker.change([this] { m_tracker.paths.clear(); });
   EXPECT_EQ(1u, m_submenu.Items().Size());
   EXPECT_EQ(Visibility::Visible, m_placeholder.Visibility());
}

TEST_F(RecentFilesMenuTest, AClickRequestsTheFullPath)
{
   m_tracker.paths = {L"C:\\a\\same.fbx", L"C:\\b\\same.fbx"};
   m_menu.attach(m_submenu);
   entry(1).click();
   EXPECT_EQ(std::vector<std::wstring> {L"C:\\b\\same.fbx"}, m_opened);

   m_menu.onOpenRequested({});
   entry(0).click();
   EXPECT_EQ(1u, m_opened.size());
}

// Opening a file reorders the tracker, which rebuilds the menu while its click still runs.
TEST_F(RecentFilesMenuTest, TheMenuMayBeRebuiltFromInsideAClick)
{
   m_tracker.paths = {L"C:\\a.fbx", L"C:\\b.fbx"};
   m_menu.attach(m_submenu);
   m_menu.onOpenRequested([this](const std::wstring& path) {
      m_tracker.change([this] { std::swap(m_tracker.paths[0], m_tracker.paths[1]); });
      m_opened.push_back(path);
   });
   entry(1).click();

   EXPECT_EQ(std::vector<std::wstring> {L"C:\\b.fbx"}, m_opened);
   EXPECT_EQ(L"b.fbx", entry(0).Text());
}
