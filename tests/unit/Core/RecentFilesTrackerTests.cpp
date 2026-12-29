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

#include "framework/Core/Object/ObjectIdentity.hpp"
#include "framework/Core/RecentFiles/ORecentFilesTracker.hpp"
#include "support/ObjectContract.hpp"
#include "support/TemporaryDirectory.hpp"

#include <set>

using namespace anka::Core::RecentFiles;

namespace
{
   using Paths = std::vector<std::wstring>;

   // The spy that replaces the database: records every call in the order it arrives.
   class FakeStore final : public IRecentFilesStore
   {
      public:
         const std::wstring& getName(void) const override { return m_identity.name(); }
         void setName(const std::wstring& name) override { m_identity.setName(name); }
         std::uint64_t getId(void) const override { return m_identity.id(); }

         bool open(const std::wstring& path) override { m_log.push_back(L"open " + path); return m_opens; }
         std::vector<RecentFile> loadAll(void) override { m_log.push_back(L"load"); return m_saved; }
         bool touch(const RecentFile& file) override { m_log.push_back(L"touch " + file.filePath); m_touched.push_back(file); return m_writes; }
         bool removeByPath(const std::wstring& path) override { m_log.push_back(L"remove " + path); return m_writes; }
         bool trim(std::size_t capacity) override { m_log.push_back(L"trim " + std::to_wstring(capacity)); return m_writes; }

         bool                    m_opens {true};
         bool                    m_writes {true};
         std::vector<RecentFile> m_saved;
         std::vector<RecentFile> m_touched;
         Paths                   m_log;

      private:
         anka::Core::Object::ObjectIdentity m_identity {L"FakeStore"};
   };

   class RecentFilesTest : public testing::Test
   {
      protected:
         // The file system and the clock are injected: no test looks at a real file.
         void build(std::size_t capacity)
         {
            auto store = std::make_unique<FakeStore>();
            m_store = store.get();
            m_tracker = std::make_unique<ORecentFilesTracker>(std::move(store), capacity,
               [this](const std::wstring& path) { return !m_missing.contains(path); }, [this] { return m_now++; });
            m_tracker->onChanged([this] { ++m_changes; });
         }

         void SetUp() override { build(3); }

         FakeStore*                           m_store {nullptr};
         std::unique_ptr<ORecentFilesTracker> m_tracker;
         std::set<std::wstring>               m_missing;
         std::int64_t                         m_now {1'000};
         int                                  m_changes {0};
   };
}

// ---------------------------------------------------------------------------------------
// open
// ---------------------------------------------------------------------------------------

TEST_F(RecentFilesTest, StartsEmpty)
{
   EXPECT_TRUE(m_tracker->files().empty());
   EXPECT_EQ(3u, m_tracker->capacity());
   EXPECT_EQ(L"RecentFilesTrackerObject", m_tracker->getName());
}

TEST_F(RecentFilesTest, HonoursTheObjectContract)
{
   ayzit::Tests::expectObjectContract(*m_tracker);
}

TEST_F(RecentFilesTest, OpenLoadsTheSavedListInOrder)
{
   m_store->m_saved = {{L"b", 2}, {L"a", 1}};

   EXPECT_TRUE(m_tracker->open(L"db"));
   EXPECT_EQ((Paths {L"b", L"a"}), m_tracker->files());
   EXPECT_EQ((Paths {L"open db", L"load"}), m_store->m_log);
}

TEST_F(RecentFilesTest, OpenPrunesVanishedFilesQuietly)
{
   m_store->m_saved = {{L"a"}, {L"yok1"}, {L"b"}, {L"yok2"}};
   m_missing = {L"yok1", L"yok2"};

   EXPECT_TRUE(m_tracker->open(L"db"));
   EXPECT_EQ((Paths {L"a", L"b"}), m_tracker->files());
   EXPECT_EQ((Paths {L"open db", L"load", L"remove yok1", L"remove yok2"}), m_store->m_log);
   EXPECT_EQ(0, m_changes);
}

TEST_F(RecentFilesTest, FailedOpenLeavesAnEmptyButUsableList)
{
   m_store->m_opens = false;
   m_store->m_saved = {{L"a"}};

   EXPECT_FALSE(m_tracker->open(L"db"));
   EXPECT_TRUE(m_tracker->files().empty());

   m_tracker->record(L"b");
   EXPECT_EQ(Paths {L"b"}, m_tracker->files());
}

// ---------------------------------------------------------------------------------------
// record
// ---------------------------------------------------------------------------------------

TEST_F(RecentFilesTest, RecordPutsTheNewestFirst)
{
   m_tracker->record(L"a");
   m_tracker->record(L"b");

   EXPECT_EQ((Paths {L"b", L"a"}), m_tracker->files());
}

TEST_F(RecentFilesTest, RecordingAgainMovesToFrontWithoutDuplicating)
{
   for (const wchar_t* path : {L"a", L"b", L"c", L"a"})
      m_tracker->record(path);

   EXPECT_EQ((Paths {L"a", L"c", L"b"}), m_tracker->files());
}

TEST_F(RecentFilesTest, OldestFallsOutBeyondCapacity)
{
   for (const wchar_t* path : {L"a", L"b", L"c", L"d", L"e"})
      m_tracker->record(path);

   EXPECT_EQ((Paths {L"e", L"d", L"c"}), m_tracker->files());
}

TEST_F(RecentFilesTest, RecordPersistsTouchThenTrimWithTheClock)
{
   m_tracker->record(L"a");

   EXPECT_EQ((Paths {L"touch a", L"trim 3"}), m_store->m_log);
   ASSERT_EQ(1u, m_store->m_touched.size());
   EXPECT_EQ(1'000, m_store->m_touched.front().openedUtc);
}

TEST_F(RecentFilesTest, ZeroCapacityRemembersNothing)
{
   build(0);
   m_tracker->record(L"a");

   EXPECT_TRUE(m_tracker->files().empty());
   EXPECT_EQ(1, m_changes);
}

TEST_F(RecentFilesTest, CapacityOfOneKeepsOnlyTheLatest)
{
   build(1);
   m_tracker->record(L"a");
   m_tracker->record(L"b");

   EXPECT_EQ(Paths {L"b"}, m_tracker->files());
}

// Paths are compared exactly: paths differing only in case are separate entries.
TEST_F(RecentFilesTest, PathsAreComparedExactly)
{
   m_tracker->record(L"C:\\A.fbx");
   m_tracker->record(L"c:\\a.fbx");

   EXPECT_EQ(2u, m_tracker->files().size());
}

// Even when the store cannot write (disk full, locked) the list keeps working this session.
TEST_F(RecentFilesTest, StoreWriteFailuresDoNotAffectTheMirror)
{
   m_store->m_writes = false;
   m_tracker->record(L"a");

   EXPECT_EQ(Paths {L"a"}, m_tracker->files());
   EXPECT_TRUE(m_tracker->discard(L"a"));
}

// ---------------------------------------------------------------------------------------
// revalidate / discard
// ---------------------------------------------------------------------------------------

TEST_F(RecentFilesTest, RevalidateKeepsExistingFilesUntouched)
{
   m_tracker->record(L"a");
   m_changes = 0;

   EXPECT_TRUE(m_tracker->revalidate(L"a"));
   EXPECT_EQ(Paths {L"a"}, m_tracker->files());
   EXPECT_EQ(0, m_changes);
}

TEST_F(RecentFilesTest, RevalidateDropsAVanishedFile)
{
   m_tracker->record(L"a");
   m_missing.insert(L"a");

   EXPECT_FALSE(m_tracker->revalidate(L"a"));
   EXPECT_TRUE(m_tracker->files().empty());
   EXPECT_EQ(L"remove a", m_store->m_log.back());
   EXPECT_EQ(2, m_changes);
}

TEST_F(RecentFilesTest, DiscardReportsWhetherItWasListed)
{
   m_tracker->record(L"a");

   EXPECT_TRUE(m_tracker->discard(L"a"));
   EXPECT_FALSE(m_tracker->discard(L"a"));
   EXPECT_TRUE(m_tracker->files().empty());
}

TEST_F(RecentFilesTest, DiscardLeavesTheOthersInOrder)
{
   for (const wchar_t* path : {L"a", L"b", L"c"})
      m_tracker->record(path);

   EXPECT_TRUE(m_tracker->discard(L"b"));
   EXPECT_EQ((Paths {L"c", L"a"}), m_tracker->files());
}

// ---------------------------------------------------------------------------------------
// Notification and default wiring
// ---------------------------------------------------------------------------------------

TEST_F(RecentFilesTest, EveryMutationNotifiesOnce)
{
   m_tracker->record(L"a");
   EXPECT_EQ(1, m_changes);

   m_tracker->discard(L"a");
   EXPECT_EQ(2, m_changes);
}

TEST_F(RecentFilesTest, ObserverSeesTheUpdatedList)
{
   Paths seen;
   m_tracker->onChanged([&] { seen = m_tracker->files(); });
   m_tracker->record(L"a");

   EXPECT_EQ(Paths {L"a"}, seen);
}

TEST_F(RecentFilesTest, ObserverCanBeDetached)
{
   m_tracker->onChanged({});
   m_tracker->record(L"a");

   EXPECT_EQ(0, m_changes);
}

// Without an injected probe the real file system is used.
TEST(RecentFilesDefaultsTest, DefaultProbeLooksAtTheRealFileSystem)
{
   const ayzit::Tests::TemporaryDirectory directory;
   ORecentFilesTracker tracker {std::make_unique<FakeStore>(), 5};

   EXPECT_TRUE(tracker.revalidate(directory.write(L"var.fbx", "x")));
   EXPECT_TRUE(tracker.revalidate(directory.path().wstring()));   // a folder counts as "existing" too
   EXPECT_FALSE(tracker.revalidate(directory.file(L"yok.fbx")));
   EXPECT_FALSE(tracker.revalidate(L""));
}

TEST(RecentFilesDefaultsTest, DefaultClockIsTheCurrentUnixTime)
{
   auto       store = std::make_unique<FakeStore>();
   FakeStore& spy {*store};
   ORecentFilesTracker tracker {std::move(store), 5};
   tracker.record(L"a");

   const auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
   EXPECT_NEAR(static_cast<double>(now), static_cast<double>(spy.m_touched.front().openedUtc), 2.0);
}
