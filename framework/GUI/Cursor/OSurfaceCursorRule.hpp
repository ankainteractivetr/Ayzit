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

#ifndef ANKA_GUI_CURSOR_OSURFACECURSORRULE_HPP
#define ANKA_GUI_CURSOR_OSURFACECURSORRULE_HPP

#include "ICursorRule.hpp"

#include <functional>

namespace anka::GUI::Cursor
{
   /*
   *
   * Concrete Surface Cursor Rule
   *
   * Claims the cursor whenever the pointer is over a given surface element (or any
   * descendant of it), deferring the actual shape to an injected provider polled per
   * move. It exists for a surface that hit-tests its OWN custom-drawn content — e.g.
   * a Direct2D HUD over a SwapChainPanel, whose clickable regions are pixels, not XAML
   * elements the visual-tree rules can see. The host computes the shape (Hand over a
   * painted button, Move over a draggable area, Default elsewhere) and feeds it back
   * through the provider. Stateless beyond its surface + provider; place it ahead of
   * the generic rules so it wins over its own region.
   *
   */
   class OSurfaceCursorRule final : public ICursorRule
   {
      public:

         using ShapeProvider = std::function<CursorShape(void)>;

         OSurfaceCursorRule(winrt::Microsoft::UI::Xaml::UIElement surface, ShapeProvider provider);

         std::optional<CursorShape> resolve(
            const winrt::Microsoft::UI::Xaml::DependencyObject& hovered) const override;

      private:

         winrt::Microsoft::UI::Xaml::UIElement m_surface;
         ShapeProvider                         m_provider;
   };
}

#endif // ANKA_GUI_CURSOR_OSURFACECURSORRULE_HPP
