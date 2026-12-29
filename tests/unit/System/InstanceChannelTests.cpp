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

#include "framework/System/Instance/OInstanceChannel.hpp"
#include "support/ObjectContract.hpp"
#include "support/win32/FakeProcess.hpp"

using anka::System::Instance::OInstanceChannel;
using ayzit::Tests::FakeProcess;

namespace
{
   using Payloads = std::vector<std::wstring>;

   // Real mutexes and message windows, under names no other process or shard uses.
   class InstanceChannelTest : public testing::Test
   {
      protected:
         void SetUp() override { FakeProcess::reset(); }
         void TearDown() override { FakeProcess::reset(); }

         static std::wstring uniqueName(void)
         {
            static int s_counter {0};
            return L"AyzitTests.Channel." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(++s_counter);
         }

         // Claims the channel and collects everything that arrives.
         void listen(void)
         {
            ASSERT_TRUE(m_owner.claim(m_name));
            m_owner.onMessage([this](const std::wstring& payload) { m_received.push_back(payload); });
         }

         const std::wstring m_name {uniqueName()};
         OInstanceChannel   m_owner;
         OInstanceChannel   m_sender;
         Payloads           m_received;
   };
}

TEST_F(InstanceChannelTest, HonoursTheObjectContract)
{
   EXPECT_EQ(L"InstanceChannelObject", m_owner.getName());
   EXPECT_EQ(L"custom", OInstanceChannel {L"custom"}.getName());
   ayzit::Tests::expectObjectContract(m_owner);
}

// ---------------------------------------------------------------------------------------
// Election
// ---------------------------------------------------------------------------------------

TEST_F(InstanceChannelTest, FirstClaimWinsAndTheSecondLoses)
{
   EXPECT_FALSE(m_owner.isOwner());
   EXPECT_TRUE(m_owner.claim(m_name));
   EXPECT_TRUE(m_owner.isOwner());

   EXPECT_FALSE(m_sender.claim(m_name));
   EXPECT_FALSE(m_sender.isOwner());
}

TEST_F(InstanceChannelTest, DifferentChannelsDoNotCompete)
{
   EXPECT_TRUE(m_owner.claim(m_name));
   EXPECT_TRUE(m_sender.claim(m_name + L".other"));
}

// The language restart depends on this: once the old instance is gone the role is free.
TEST_F(InstanceChannelTest, DestructionFreesTheChannel)
{
   {
      OInstanceChannel first;
      ASSERT_TRUE(first.claim(m_name));
   }

   EXPECT_TRUE(m_owner.claim(m_name));
}

TEST_F(InstanceChannelTest, ALoserCanClaimLater)
{
   auto first = std::make_unique<OInstanceChannel>();
   ASSERT_TRUE(first->claim(m_name));
   ASSERT_FALSE(m_sender.claim(m_name));

   first.reset();
   EXPECT_TRUE(m_sender.claim(m_name));
}

// ---------------------------------------------------------------------------------------
// Messages
// ---------------------------------------------------------------------------------------

TEST_F(InstanceChannelTest, DeliversPayloadsInOrder)
{
   listen();

   EXPECT_TRUE(m_sender.send(m_name, L"open\nC:\\a.fbx"));
   EXPECT_TRUE(m_sender.send(m_name, L"\u015F\u0131 \U0001F600"));
   EXPECT_EQ((Payloads {L"open\nC:\\a.fbx", L"\u015F\u0131 \U0001F600"}), m_received);
   EXPECT_TRUE(FakeProcess::instance().sleeps.empty());   // no retry was needed
}

TEST_F(InstanceChannelTest, DeliversEmptyAndLargePayloads)
{
   listen();
   const std::wstring large(500'000, L'x');

   EXPECT_TRUE(m_sender.send(m_name, L""));
   EXPECT_TRUE(m_sender.send(m_name, large));
   EXPECT_EQ((Payloads {L"", large}), m_received);
}

// Trailing terminators (a sender that counts them in) are trimmed, inner ones are kept.
TEST_F(InstanceChannelTest, TrimsTrailingNulls)
{
   using namespace std::string_literals;
   listen();
   m_sender.send(m_name, L"a\0b\0\0"s);

   ASSERT_EQ(1u, m_received.size());
   EXPECT_EQ(L"a\0b"s, m_received.front());
}

TEST_F(InstanceChannelTest, AMessageWithoutAListenerIsStillDelivered)
{
   ASSERT_TRUE(m_owner.claim(m_name));

   EXPECT_TRUE(m_sender.send(m_name, L"x"));
}

TEST_F(InstanceChannelTest, ChannelsDoNotReceiveEachOthersMessages)
{
   listen();
   OInstanceChannel other;
   int              otherCount {0};
   ASSERT_TRUE(other.claim(m_name + L".other"));
   other.onMessage([&otherCount](const std::wstring&) { ++otherCount; });

   m_sender.send(m_name, L"x");
   EXPECT_EQ(1u, m_received.size());
   EXPECT_EQ(0, otherCount);
}

TEST_F(InstanceChannelTest, TheLatestListenerReplacesTheEarlierOne)
{
   listen();
   m_owner.onMessage({});
   EXPECT_TRUE(m_sender.send(m_name, L"x"));

   EXPECT_TRUE(m_received.empty());
}

// ---------------------------------------------------------------------------------------
// Retry
// ---------------------------------------------------------------------------------------

TEST_F(InstanceChannelTest, GivesUpAfterTwoSecondsWithoutAnOwner)
{
   EXPECT_FALSE(m_sender.send(m_name, L"x"));

   const std::vector<DWORD>& sleeps {FakeProcess::instance().sleeps};
   EXPECT_EQ(std::vector<DWORD>(40, 50), sleeps);
}

// Explorer starts one process per selected file at once: the winner may still be creating its
// window when the losers already send.
TEST_F(InstanceChannelTest, WaitsForAnOwnerThatIsStillStarting)
{
   FakeProcess::instance().onSleep = [this](std::size_t count) { if (count == 5) listen(); };

   EXPECT_TRUE(m_sender.send(m_name, L"late"));
   EXPECT_EQ(Payloads {L"late"}, m_received);
   EXPECT_EQ(5u, FakeProcess::instance().sleeps.size());
}

// The owner must not run against its own mutex and lose.
TEST_F(InstanceChannelTest, ClaimingTwiceKeepsReportingOwnership)
{
   ASSERT_TRUE(m_owner.claim(m_name));

   EXPECT_TRUE(m_owner.claim(m_name));
   EXPECT_TRUE(m_owner.isOwner());
}

TEST_F(InstanceChannelTest, AnObjectOwnsOnlyOneChannel)
{
   ASSERT_TRUE(m_owner.claim(m_name));
   EXPECT_FALSE(m_owner.claim(m_name + L".other"));

   EXPECT_TRUE(m_owner.isOwner());
   EXPECT_TRUE(m_sender.claim(m_name + L".other"));   // the refused name stayed free
}

// A leaked handle would keep the channel occupied after its owner is gone.
TEST_F(InstanceChannelTest, ClaimingTwiceStillFreesTheChannelAtTheEnd)
{
   {
      OInstanceChannel owner;
      owner.claim(m_name);
      owner.claim(m_name);
   }

   EXPECT_TRUE(m_sender.claim(m_name));
}
