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

#include "framework/GUI/DragDrop/OFileDropTarget.hpp"
#include "support/MessagePump.hpp"
#include "support/ObjectContract.hpp"
#include "support/TemporaryDirectory.hpp"

#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>

using anka::GUI::DragDrop::OFileDropTarget;
using ayzit::Tests::await;
using winrt::Microsoft::UI::Xaml::DragEventArgs;
using winrt::Microsoft::UI::Xaml::UIElement;
using namespace winrt::Windows::ApplicationModel::DataTransfer;
using namespace winrt::Windows::Storage;

namespace
{
   using Paths = std::vector<std::wstring>;

   // Real files in real data packages: only the drag gesture itself is simulated.
   class FileDropTargetTest : public testing::Test
   {
      protected:
         void SetUp() override
         {
            m_target = std::make_unique<OFileDropTarget>();
            m_target->attach(m_surface);
            m_target->onFileDropped([this](const std::wstring& path) { m_dropped.push_back(path); });
         }

         std::wstring file(const wchar_t* name) const
         {
            m_directory.write(name, "x");
            return m_directory.file(name);
         }

         static DragEventArgs dragOf(const std::vector<IStorageItem>& items)
         {
            const DataPackage package;
            package.SetStorageItems(items);
            const DragEventArgs args;
            args.DataView(package.GetView());
            return args;
         }

         static DragEventArgs dragOfFiles(const Paths& paths)
         {
            std::vector<IStorageItem> items;
            for (const std::wstring& path : paths)
               items.push_back(await(StorageFile::GetFileFromPathAsync(path)));
            return dragOf(items);
         }

         static DragEventArgs dragOfText(void)
         {
            const DataPackage package;
            package.SetText(L"C:\\not\\a\\file.fbx");
            const DragEventArgs args;
            args.DataView(package.GetView());
            return args;
         }

         // Drops, then lets the asynchronous payload query finish.
         void drop(const DragEventArgs& args, std::chrono::milliseconds patience = std::chrono::seconds {10})
         {
            const std::size_t before {m_dropped.size()};
            m_surface.raiseDrop(nullptr, args);
            ayzit::Tests::pumpUntil([&] { return m_dropped.size() > before; }, patience);
         }

         // For drops that must deliver nothing: long enough for a wrong delivery to show up.
         void dropExpectingNothing(const DragEventArgs& args) { drop(args, std::chrono::milliseconds {200}); }

         ayzit::Tests::TemporaryDirectory m_directory;
         UIElement                        m_surface;
         std::unique_ptr<OFileDropTarget> m_target;
         Paths                            m_dropped;
   };
}

TEST_F(FileDropTargetTest, HonoursTheObjectContract)
{
   EXPECT_EQ(L"FileDropTargetObject", m_target->getName());
   ayzit::Tests::expectObjectContract(*m_target);
}

TEST_F(FileDropTargetTest, AttachingEnablesDrops)
{
   EXPECT_TRUE(m_surface.AllowDrop());
   EXPECT_EQ(1u, m_surface.DragOverHandlers());
   EXPECT_EQ(1u, m_surface.DropHandlers());
}

// ---------------------------------------------------------------------------------------
// Drag over
// ---------------------------------------------------------------------------------------

TEST_F(FileDropTargetTest, OffersACopyForFilesOnly)
{
   const DragEventArgs files {dragOfFiles({file(L"a.fbx")})};
   m_surface.raiseDragOver(nullptr, files);
   EXPECT_EQ(DataPackageOperation::Copy, files.AcceptedOperation());
   EXPECT_TRUE(files.Handled());

   const DragEventArgs text {dragOfText()};
   m_surface.raiseDragOver(nullptr, text);
   EXPECT_EQ(DataPackageOperation::None, text.AcceptedOperation());
}

// ---------------------------------------------------------------------------------------
// Drop
// ---------------------------------------------------------------------------------------

TEST_F(FileDropTargetTest, WithoutAFilterEveryFileIsDelivered)
{
   const std::wstring path {file(L"\u015Fekil.xyz")};
   drop(dragOfFiles({path}));

   EXPECT_EQ(Paths {path}, m_dropped);
}

TEST_F(FileDropTargetTest, TheFilterIgnoresCase)
{
   m_target->allowExtensions({L".fbx", L".GLB"});
   const std::wstring upper {file(L"a.FBX")};
   const std::wstring lower {file(L"b.glb")};
   drop(dragOfFiles({upper}));
   drop(dragOfFiles({lower}));

   EXPECT_EQ((Paths {upper, lower}), m_dropped);
}

TEST_F(FileDropTargetTest, TheFirstMatchingFileIsDeliveredOnce)
{
   m_target->allowExtensions({L".fbx"});
   const std::wstring match {file(L"b.fbx")};
   drop(dragOfFiles({file(L"a.txt"), match, file(L"c.fbx")}));

   EXPECT_EQ(Paths {match}, m_dropped);
}

TEST_F(FileDropTargetTest, UnwantedPayloadsAreIgnored)
{
   m_target->allowExtensions({L".fbx"});
   dropExpectingNothing(dragOfFiles({file(L"a.txt"), file(L"noextension")}));
   dropExpectingNothing(dragOfText());

   EXPECT_TRUE(m_dropped.empty());
}

// A folder named like a model is still not a model.
TEST_F(FileDropTargetTest, FoldersAreNeverDelivered)
{
   std::filesystem::create_directory(m_directory.file(L"folder.fbx"));
   const std::vector<IStorageItem> items {await(StorageFolder::GetFolderFromPathAsync(m_directory.file(L"folder.fbx")))};
   dropExpectingNothing(dragOf(items));

   EXPECT_TRUE(m_dropped.empty());
}

TEST_F(FileDropTargetTest, AnEmptyFilterListLiftsTheFilterAgain)
{
   m_target->allowExtensions({L".fbx"});
   m_target->allowExtensions({});
   const std::wstring path {file(L"a.txt")};
   drop(dragOfFiles({path}));

   EXPECT_EQ(Paths {path}, m_dropped);
}

TEST_F(FileDropTargetTest, WithoutAListenerADropIsHarmless)
{
   m_target->onFileDropped({});
   dropExpectingNothing(dragOfFiles({file(L"a.fbx")}));

   EXPECT_TRUE(m_dropped.empty());
}

// The payload query is asynchronous; the window may close before it completes.
TEST_F(FileDropTargetTest, TheTargetMayDieWhileADropIsInFlight)
{
   const std::wstring  path {file(L"a.fbx")};
   const DragEventArgs args {dragOfFiles({path})};
   m_surface.raiseDrop(nullptr, args);
   m_target.reset();

   EXPECT_TRUE(ayzit::Tests::pumpUntil([this] { return !m_dropped.empty(); }));
   EXPECT_EQ(Paths {path}, m_dropped);
   EXPECT_EQ(0u, m_surface.DropHandlers());
}

TEST_F(FileDropTargetTest, RebindingReleasesTheOldSurface)
{
   const UIElement other;
   m_target->attach(other);

   EXPECT_EQ(0u, m_surface.DropHandlers());
   EXPECT_EQ(1u, other.DropHandlers());
}
