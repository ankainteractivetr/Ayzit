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

#include "framework/GUI/Cursor/OClickableCursorRule.hpp"
#include "framework/GUI/Cursor/OHoverCursorController.hpp"
#include "framework/GUI/Cursor/OSurfaceCursorRule.hpp"
#include "framework/GUI/Cursor/OViewportDragCursorRule.hpp"
#include "support/ObjectContract.hpp"

using namespace anka::GUI::Cursor;
using winrt::Microsoft::UI::Xaml::DependencyObject;
using winrt::Microsoft::UI::Xaml::FrameworkElement;
using winrt::Microsoft::UI::Xaml::UIElement;
using winrt::Microsoft::UI::Xaml::Controls::Primitives::ButtonBase;
using winrt::Microsoft::UI::Xaml::Controls::Primitives::SelectorItem;
using winrt::Microsoft::UI::Xaml::Input::PointerRoutedEventArgs;
using winrt::Microsoft::UI::Xaml::Media::VisualTreeHelper;

namespace
{
   // root > surface > child, the shape every rule walks upwards.
   struct Tree
   {
      Tree()
      {
         VisualTreeHelper::setParent(surface, root);
         VisualTreeHelper::setParent(child, surface);
      }

      FrameworkElement root;
      FrameworkElement surface;
      FrameworkElement child;
   };

   // Answers a fixed shape and counts how often it was asked.
   class StubRule final : public ICursorRule
   {
      public:
         StubRule(std::optional<CursorShape> answer, int& calls) : m_answer {answer}, m_calls {calls} {}

         std::optional<CursorShape> resolve(const DependencyObject&) const override
         {
            ++m_calls;
            return m_answer;
         }

      private:
         std::optional<CursorShape> m_answer;
         int&                       m_calls;
   };

   class HoverCursorTest : public testing::Test
   {
      protected:
         std::unique_ptr<OHoverCursorController> make(std::optional<CursorShape> first, std::optional<CursorShape> second)
         {
            std::vector<std::unique_ptr<ICursorRule>> rules;
            rules.push_back(std::make_unique<StubRule>(first, m_firstCalls));
            rules.push_back(std::make_unique<StubRule>(second, m_secondCalls));

            return std::make_unique<OHoverCursorController>(m_host, std::move(rules), [this](CursorShape shape) { m_shown.push_back(shape); });
         }

         void moveOver(const DependencyObject& element) const
         {
            const PointerRoutedEventArgs args;
            args.OriginalSource(element);
            m_host.raisePointerMoved(nullptr, args);
         }

         UIElement                m_host;
         int                      m_firstCalls {0};
         int                      m_secondCalls {0};
         std::vector<CursorShape> m_shown;
   };

   using Shapes = std::vector<CursorShape>;
}

// ---------------------------------------------------------------------------------------
// Clickable rule
// ---------------------------------------------------------------------------------------

TEST(ClickableCursorRuleTest, ClaimsButtonsTilesAndWhateverIsInsideThem)
{
   const ButtonBase       button;
   const SelectorItem     tile;
   const FrameworkElement label;
   VisualTreeHelper::setParent(label, button);

   EXPECT_EQ(CursorShape::Hand, OClickableCursorRule {}.resolve(button));
   EXPECT_EQ(CursorShape::Hand, OClickableCursorRule {}.resolve(tile));
   EXPECT_EQ(CursorShape::Hand, OClickableCursorRule {}.resolve(label));
}

TEST(ClickableCursorRuleTest, LeavesPlainAndDisabledElementsAlone)
{
   const Tree       tree;
   const ButtonBase disabled;
   disabled.IsEnabled(false);

   EXPECT_FALSE(OClickableCursorRule {}.resolve(tree.child).has_value());
   EXPECT_FALSE(OClickableCursorRule {}.resolve(disabled).has_value());
   EXPECT_FALSE(OClickableCursorRule {}.resolve(nullptr).has_value());
}

// The walk goes on past a disabled button: an enabled tile around it is still clickable.
TEST(ClickableCursorRuleTest, ADisabledButtonDoesNotHideAnEnabledAncestor)
{
   const ButtonBase   disabled;
   const SelectorItem tile;
   disabled.IsEnabled(false);
   VisualTreeHelper::setParent(disabled, tile);

   EXPECT_EQ(CursorShape::Hand, OClickableCursorRule {}.resolve(disabled));
}

// ---------------------------------------------------------------------------------------
// Surface rules
// ---------------------------------------------------------------------------------------

TEST(SurfaceCursorRuleTest, AsksTheProviderForItsSubtreeOnly)
{
   const Tree               tree;
   CursorShape              shape {CursorShape::Hand};
   const OSurfaceCursorRule rule {tree.surface, [&shape] { return shape; }};

   EXPECT_EQ(CursorShape::Hand, rule.resolve(tree.surface));
   shape = CursorShape::Move;
   EXPECT_EQ(CursorShape::Move, rule.resolve(tree.child));
   EXPECT_FALSE(rule.resolve(tree.root).has_value());
   EXPECT_FALSE(rule.resolve(FrameworkElement {}).has_value());
}

TEST(SurfaceCursorRuleTest, WithoutAProviderClaimsNothing)
{
   const Tree tree;

   EXPECT_FALSE((OSurfaceCursorRule {tree.surface, {}}.resolve(tree.surface).has_value()));
}

TEST(ViewportDragCursorRuleTest, ShowsMoveOnlyWhileDraggable)
{
   const Tree                    tree;
   bool                          draggable {true};
   const OViewportDragCursorRule rule {tree.surface, [&draggable] { return draggable; }};
   EXPECT_EQ(CursorShape::Move, rule.resolve(tree.surface));
   EXPECT_EQ(CursorShape::Move, rule.resolve(tree.child));
   EXPECT_FALSE(rule.resolve(tree.root).has_value());

   draggable = false;
   EXPECT_FALSE(rule.resolve(tree.child).has_value());
   EXPECT_FALSE((OViewportDragCursorRule {tree.surface, {}}.resolve(tree.child).has_value()));
}

// ---------------------------------------------------------------------------------------
// Controller
// ---------------------------------------------------------------------------------------

TEST_F(HoverCursorTest, HonoursTheObjectContract)
{
   const auto controller = make({}, {});

   EXPECT_EQ(L"HoverCursorControllerObject", controller->getName());
   ayzit::Tests::expectObjectContract(*controller);
}

TEST_F(HoverCursorTest, TheFirstClaimWins)
{
   const auto controller = make(CursorShape::Hand, CursorShape::Move);
   moveOver(FrameworkElement {});

   EXPECT_EQ(Shapes {CursorShape::Hand}, m_shown);
   EXPECT_EQ(0, m_secondCalls);
}

TEST_F(HoverCursorTest, LaterRulesAndTheArrowAreFallbacks)
{
   const auto second = make({}, CursorShape::Move);
   moveOver(FrameworkElement {});
   EXPECT_EQ(CursorShape::Move, m_shown.back());

   const auto none = make({}, {});
   moveOver(FrameworkElement {});
   EXPECT_EQ(CursorShape::Default, m_shown.back());
}

TEST_F(HoverCursorTest, LeavingShowsTheArrowWithoutAskingTheRules)
{
   const auto controller = make(CursorShape::Hand, {});
   moveOver(FrameworkElement {});
   m_host.raisePointerExited(nullptr, PointerRoutedEventArgs {});
   controller->refresh();

   EXPECT_EQ((Shapes {CursorShape::Hand, CursorShape::Default, CursorShape::Default}), m_shown);
   EXPECT_EQ(1, m_firstCalls);
}

TEST_F(HoverCursorTest, RefreshReevaluatesTheHoveredElement)
{
   const auto controller = make(CursorShape::Move, {});
   controller->refresh();   // nothing hovered yet
   moveOver(FrameworkElement {});
   controller->refresh();

   EXPECT_EQ((Shapes {CursorShape::Default, CursorShape::Move, CursorShape::Move}), m_shown);
}

TEST_F(HoverCursorTest, AnEmptySinkIsAllowedAndDestructionUnsubscribes)
{
   {
      const OHoverCursorController controller {m_host, {}, {}};
      moveOver(FrameworkElement {});
      EXPECT_EQ(1u, m_host.PointerMovedHandlers());
   }
   EXPECT_EQ(0u, m_host.PointerMovedHandlers());
   EXPECT_EQ(0u, m_host.PointerExitedHandlers());
}
