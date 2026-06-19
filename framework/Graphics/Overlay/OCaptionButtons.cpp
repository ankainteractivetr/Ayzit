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
#include "OCaptionButtons.hpp"

#include <d2d1_1.h>
#include <dwrite.h>

using namespace anka::Graphics::Overlay;


namespace
{
   // Segoe MDL2 Assets glyph code points (numeric to stay ASCII-only): minimize
   // E921, maximize E922, restore E923, close E8BB.
   constexpr wchar_t k_minimize {static_cast<wchar_t>(0xE921)};
   constexpr wchar_t k_maximize {static_cast<wchar_t>(0xE922)};
   constexpr wchar_t k_restore  {static_cast<wchar_t>(0xE923)};
   constexpr wchar_t k_close    {static_cast<wchar_t>(0xE8BB)};

   constexpr float k_btnW {30.0f};
   constexpr float k_btnH {28.0f};
   constexpr float k_gap {6.0f};
   constexpr float k_top {8.0f};
   constexpr float k_right {10.0f};
   constexpr float k_radius {6.0f};

   bool inside(const D2D1_RECT_F& rect, float x, float y)
   {
      return x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom;
   }
}


// -----------------------------------------------------------------------------
// OCaptionButtons::Impl Definition
// -----------------------------------------------------------------------------
struct OCaptionButtons::Impl
{
   CaptionButton m_hovered {CaptionButton::None};
   CaptionButton m_pressed {CaptionButton::None};
   bool          m_maximized {false};
   D2D1_COLOR_F  m_accent {0.42f, 0.82f, 0.92f, 1.0f};

   winrt::com_ptr<IDWriteTextFormat> m_glyphFormat;   // device-independent -- cached

   void ensureFormat(IDWriteFactory* dwrite)
   {
      if (m_glyphFormat)
         return;

      winrt::check_hresult(dwrite->CreateTextFormat(L"Segoe MDL2 Assets", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
         DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 10.0f, L"en-us", m_glyphFormat.put()));
      m_glyphFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
      m_glyphFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
   }

   winrt::com_ptr<ID2D1SolidColorBrush> makeBrush(ID2D1DeviceContext* d2d, const D2D1_COLOR_F& colour) const
   {
      winrt::com_ptr<ID2D1SolidColorBrush> brush;
      winrt::check_hresult(d2d->CreateSolidColorBrush(colour, brush.put()));

      return brush;
   }

   // Slot 2 (close) sits flush right; the others step left by a button + gap each.
   D2D1_RECT_F rectFor(int slot, float widthDip) const
   {
      const float left {widthDip - k_right - (3 - slot) * k_btnW - (2 - slot) * k_gap};

      return {left, k_top, left + k_btnW, k_top + k_btnH};
   }

   CaptionButton hitTest(float x, float y, float widthDip) const
   {
      for (int slot = 0; slot < 3; ++slot)
         if (inside(rectFor(slot, widthDip), x, y))
            return static_cast<CaptionButton>(slot);

      return CaptionButton::None;
   }

   wchar_t glyphFor(int slot) const
   {
      if (slot == 0)
         return k_minimize;
      if (slot == 1)
         return m_maximized ? k_restore : k_maximize;

      return k_close;
   }

   // The hover / pressed plate: close glows red (the universal affordance), the rest
   // glow in the accent; a press deepens the wash.
   D2D1_COLOR_F plateColour(CaptionButton button) const
   {
      const float alpha {button == m_pressed ? 0.42f : 0.24f};
      if (button == CaptionButton::Close)
         return {1.0f, 0.40f, 0.46f, alpha};

      return {m_accent.r, m_accent.g, m_accent.b, alpha};
   }

   D2D1_COLOR_F glyphColour(CaptionButton button) const
   {
      if (button != m_hovered && button != m_pressed)
         return m_accent;

      return button == CaptionButton::Close ? D2D1_COLOR_F {0.98f, 0.99f, 1.0f, 1.0f}
                                            : D2D1_COLOR_F {0.80f, 0.93f, 0.98f, 1.0f};
   }

   // A dark outline behind the glyph so the cyan caption stays legible on the light-
   // gray empty viewport (and any bright backdrop), like the FPS readout's halo.
   void drawGlyph(ID2D1DeviceContext* d2d, wchar_t glyph, const D2D1_RECT_F& rect, const D2D1_COLOR_F& colour) const
   {
      const auto halo = makeBrush(d2d, D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.5f));
      constexpr float d {1.0f};

      for (const D2D1_POINT_2F o : {D2D1_POINT_2F {-d, -d}, {d, -d}, {-d, d}, {d, d}})
         d2d->DrawText(&glyph, 1, m_glyphFormat.get(),
            {rect.left + o.x, rect.top + o.y, rect.right + o.x, rect.bottom + o.y}, halo.get());

      d2d->DrawText(&glyph, 1, m_glyphFormat.get(), rect, makeBrush(d2d, colour).get());
   }

   void drawButton(ID2D1DeviceContext* d2d, int slot, float widthDip) const
   {
      const CaptionButton button {static_cast<CaptionButton>(slot)};
      const D2D1_RECT_F rect {rectFor(slot, widthDip)};

      if (button == m_hovered || button == m_pressed)
         d2d->FillRoundedRectangle(D2D1::RoundedRect(rect, k_radius, k_radius), makeBrush(d2d, plateColour(button)).get());

      drawGlyph(d2d, glyphFor(slot), rect, glyphColour(button));
   }

   void draw(ID2D1DeviceContext* d2d, IDWriteFactory* dwrite, float widthDip)
   {
      ensureFormat(dwrite);

      for (int slot = 0; slot < 3; ++slot)
         drawButton(d2d, slot, widthDip);
   }
};


// -----------------------------------------------------------------------------
// OCaptionButtons Implementation
// -----------------------------------------------------------------------------
OCaptionButtons::OCaptionButtons() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OCaptionButtons::~OCaptionButtons() noexcept = default;
// -----------------------------------------------------------------------------
void OCaptionButtons::setAccent(float red, float green, float blue)
{
   m_pImpl->m_accent = {red, green, blue, 1.0f};
}
// -----------------------------------------------------------------------------
void OCaptionButtons::setHovered(CaptionButton button)
{
   m_pImpl->m_hovered = button;
}
// -----------------------------------------------------------------------------
void OCaptionButtons::setPressed(CaptionButton button)
{
   m_pImpl->m_pressed = button;
}
// -----------------------------------------------------------------------------
void OCaptionButtons::setMaximized(bool maximized)
{
   m_pImpl->m_maximized = maximized;
}
// -----------------------------------------------------------------------------
CaptionButton OCaptionButtons::hitTest(float xDip, float yDip, float widthDip) const
{
   return m_pImpl->hitTest(xDip, yDip, widthDip);
}
// -----------------------------------------------------------------------------
void OCaptionButtons::draw(ID2D1DeviceContext* context, IDWriteFactory* dwrite, float widthDip)
{
   m_pImpl->draw(context, dwrite, widthDip);
}
// -----------------------------------------------------------------------------
