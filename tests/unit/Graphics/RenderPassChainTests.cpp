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

#include "framework/Graphics/Renderer/IRenderPass.hpp"
#include "framework/Graphics/Renderer/OPassContext.hpp"
#include "framework/Graphics/Renderer/ORenderPassChain.hpp"

using namespace anka::Graphics::Renderer;

namespace
{
   using Journal = std::vector<std::wstring>;

   // Spy: writes every call into a journal shared by all passes, so the order is visible.
   class SpyPass final : public IRenderPass
   {
      public:
         SpyPass(const wchar_t* name, Journal& journal, bool builds = true) : m_name {name}, m_journal {journal}, m_builds {builds} {}

         const wchar_t* name(void) const override { return m_name; }
         bool build(OPassContext&) override { note(L"build"); return m_builds; }
         void onResize(OPassContext&, std::uint32_t width, std::uint32_t height) override { note(L"resize" + std::to_wstring(width) + L"x" + std::to_wstring(height)); }
         void execute(OPassContext&) override { note(L"execute"); }
         void releaseDevice(void) override { note(L"release"); }
         bool isEnabled(void) const override { return m_enabled; }
         void setEnabled(bool enabled) override { m_enabled = enabled; }

      private:
         void note(const std::wstring& call) { m_journal.push_back(m_name + (L"." + call)); }

         const wchar_t* m_name;
         Journal&       m_journal;
         bool           m_builds;
         bool           m_enabled {true};
   };

   class RenderPassChainTest : public testing::Test
   {
      protected:
         void add(const wchar_t* name, bool builds = true) { m_chain.add(std::make_unique<SpyPass>(name, m_journal, builds)); }

         Journal          m_journal;
         OPassContext     m_context;
         ORenderPassChain m_chain;
   };
}

TEST_F(RenderPassChainTest, AnEmptyChainDoesNothing)
{
   EXPECT_TRUE(m_chain.build(m_context));
   m_chain.execute(m_context);
   m_chain.releaseDevice();
   m_chain.add(nullptr);
   m_chain.execute(m_context);

   EXPECT_EQ(nullptr, m_chain.find(L"a"));
}

TEST_F(RenderPassChainTest, PassesRunInTheOrderTheyWereAdded)
{
   add(L"a");
   add(L"b");
   EXPECT_TRUE(m_chain.build(m_context));
   m_chain.onResize(m_context, 3, 4);
   m_chain.execute(m_context);
   m_chain.releaseDevice();

   EXPECT_EQ((Journal {L"a.build", L"b.build", L"a.resize3x4", L"b.resize3x4", L"a.execute", L"b.execute", L"a.release", L"b.release"}), m_journal);
}

TEST_F(RenderPassChainTest, TheFirstFailedBuildStopsTheRest)
{
   add(L"a");
   add(L"b", false);
   add(L"c");

   EXPECT_FALSE(m_chain.build(m_context));
   EXPECT_EQ((Journal {L"a.build", L"b.build"}), m_journal);
}

// A disabled pass skips drawing only; it still follows the window and frees its memory.
TEST_F(RenderPassChainTest, DisabledPassesOnlySkipDrawing)
{
   add(L"a");
   add(L"b");
   m_chain.find(L"a")->setEnabled(false);
   m_chain.execute(m_context);
   m_chain.onResize(m_context, 1, 1);
   m_chain.releaseDevice();

   EXPECT_EQ((Journal {L"b.execute", L"a.resize1x1", L"b.resize1x1", L"a.release", L"b.release"}), m_journal);
}

TEST_F(RenderPassChainTest, FindsByExactName)
{
   add(L"a");
   add(L"b");

   ASSERT_NE(nullptr, m_chain.find(L"b"));
   EXPECT_STREQ(L"b", m_chain.find(L"b")->name());
   EXPECT_EQ(nullptr, m_chain.find(L"B"));
   EXPECT_EQ(nullptr, m_chain.find(L""));
}
