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
#include "OViewportControls.hpp"

#include <d2d1_1.h>
#include <dwrite.h>

#include <algorithm>
#include <cmath>

using namespace anka::Graphics::Overlay;


namespace
{
   // The whole menu is drawn 1.5x larger than its base layout (user request); every
   // size below derives from its base value times this single factor.
   constexpr float k_scale {1.5f};

   // Header row (top-center) and dropdown geometry, all in DIPs.
   constexpr float k_top {48.0f};           // BELOW the 40-DIP window-drag title strip,
                                            // so the headers receive clicks directly
   constexpr float k_headerW {38.0f * k_scale};
   constexpr float k_headerH {30.0f * k_scale};
   constexpr float k_headerGap {8.0f * k_scale};
   constexpr float k_headerRadius {7.0f * k_scale};

   constexpr float k_itemW {44.0f * k_scale};
   constexpr float k_itemH {40.0f * k_scale};
   constexpr float k_itemGap {6.0f * k_scale};
   constexpr float k_itemRadius {8.0f * k_scale};

   constexpr float k_cardPad {7.0f * k_scale};        // padding inside a container card
   constexpr float k_cardGap {8.0f * k_scale};        // between stacked cards
   constexpr float k_cardRadius {11.0f * k_scale};
   constexpr float k_panelGap {8.0f * k_scale};       // header bottom -> first card
   constexpr float k_edgeMargin {10.0f};
   constexpr float k_labelHeight {20.0f * k_scale};
   constexpr float k_labelPad {11.0f * k_scale};      // horizontal padding inside the label pill

   constexpr float k_itemIconInset {11.0f * k_scale};      // icon padding inside an item button
   constexpr float k_headerIconInsetX {10.0f * k_scale};
   constexpr float k_headerIconInsetY {9.0f * k_scale};
   constexpr float k_labelFontSize {12.5f * k_scale};
   constexpr float k_dotRadius {1.9f * k_scale};           // a Point-fill icon dot
   constexpr float k_arrowBarb {4.5f * k_scale};           // axis-view arrowhead

   // Each functional group's signature color (the app palette): Scene teal, View
   // rose-gold ("Gul Tanricasi"), Render warm amber.
   constexpr D2D1_COLOR_F k_accent[3] {
      {0.36f, 0.82f, 0.80f, 1.0f},
      {0.95f, 0.65f, 0.60f, 1.0f},
      {0.97f, 0.78f, 0.42f, 1.0f}};

   constexpr D2D1_COLOR_F k_plateDark     {0.06f, 0.07f, 0.10f, 0.55f};   // resting button plate
   constexpr D2D1_COLOR_F k_panelBg       {0.04f, 0.05f, 0.07f, 0.66f};   // container card background
   constexpr D2D1_COLOR_F k_iconRest      {0.82f, 0.85f, 0.90f, 1.0f};    // inactive icon ink
   constexpr D2D1_COLOR_F k_iconActiveInk {0.05f, 0.06f, 0.09f, 1.0f};    // icon on a bright plate
   constexpr D2D1_COLOR_F k_disabledInk   {0.55f, 0.57f, 0.61f, 0.70f};   // no model loaded

   // The container membership of each header, as contiguous item ranges.
   constexpr VpItem k_scene[]     {VpItem::ShowGrid, VpItem::ShowSkybox};
   constexpr VpItem k_viewPersp[] {VpItem::ViewPerspective};
   constexpr VpItem k_viewAxes[]  {VpItem::ViewTop, VpItem::ViewBack, VpItem::ViewLeft, VpItem::ViewRight, VpItem::ViewBottom};
   constexpr VpItem k_shading[]   {VpItem::ShadeLit, VpItem::ShadeUnlit, VpItem::ShadeLightingOnly};
   constexpr VpItem k_fill[]      {VpItem::FillSolid, VpItem::FillWireframe, VpItem::FillPoint};

   struct Span { const VpItem* items; int count; };

   bool inside(const D2D1_RECT_F& r, float x, float y)
   {
      return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
   }

   float spanW(const D2D1_RECT_F& r) { return r.right - r.left; }
   float spanH(const D2D1_RECT_F& r) { return r.bottom - r.top; }

   // A point at fractional coordinates within a box (0,0 = top-left, 1,1 = bottom-right).
   D2D1_POINT_2F at(const D2D1_RECT_F& b, float fx, float fy)
   {
      return {b.left + spanW(b) * fx, b.top + spanH(b) * fy};
   }

   // A sub-rectangle expressed as fractions of a box.
   D2D1_RECT_F subRect(const D2D1_RECT_F& b, float fl, float ft, float fr, float fb)
   {
      return {b.left + spanW(b) * fl, b.top + spanH(b) * ft, b.left + spanW(b) * fr, b.top + spanH(b) * fb};
   }

   D2D1_RECT_F inset(const D2D1_RECT_F& r, float dx, float dy)
   {
      return {r.left + dx, r.top + dy, r.right - dx, r.bottom - dy};
   }

   D2D1_COLOR_F withAlpha(const D2D1_COLOR_F& c, float a) { return {c.r, c.g, c.b, a}; }

   int itemIndex(VpItem item) { return static_cast<int>(item); }
   bool inRange(VpItem item, VpItem lo, VpItem hi)
   {
      return itemIndex(item) >= itemIndex(lo) && itemIndex(item) <= itemIndex(hi);
   }

   int groupOf(VpItem item)
   {
      if (inRange(item, VpItem::ViewPerspective, VpItem::ViewBottom))
         return 1;
      if (inRange(item, VpItem::ShadeLit, VpItem::FillPoint))
         return 2;

      return 0;   // Scene toggles
   }
}


// A flat layout of the open dropdown: its overall bounds, the container cards, and every
// item button -- computed once, shared by draw() and hitTest() so they never drift.
struct PanelLayout
{
   D2D1_RECT_F panel {};
   D2D1_RECT_F cards[2] {};
   int         cardCount {0};

   struct Entry { D2D1_RECT_F rect; VpItem item; };
   Entry       items[6] {};
   int         itemCount {0};
};


// -----------------------------------------------------------------------------
// OViewportControls::Impl Definition
// -----------------------------------------------------------------------------
struct OViewportControls::Impl
{
   bool         m_enabled {false};
   VpState      m_state {};
   VpHeader     m_open {VpHeader::None};
   VpHit        m_hover {};
   VpHit        m_pressed {};
   std::wstring m_hoverLabel;

   winrt::com_ptr<IDWriteTextFormat> m_labelFormat;   // device-independent -- cached

   void ensureFormats(IDWriteFactory* dwrite)
   {
      if (m_labelFormat)
         return;

      winrt::check_hresult(dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
         DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, k_labelFontSize, L"en-us", m_labelFormat.put()));
      m_labelFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
      m_labelFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
      m_labelFormat->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);   // one line; the pill sizes to it
   }

   //
   // Layout
   //

   // The three header buttons, centered as a group near the top.
   D2D1_RECT_F headerRect(int slot, float widthDip) const
   {
      const float groupW = 3.0f * k_headerW + 2.0f * k_headerGap;
      const float left   = (widthDip - groupW) * 0.5f + slot * (k_headerW + k_headerGap);

      return {left, k_top, left + k_headerW, k_top + k_headerH};
   }

   int containersFor(VpHeader header, Span out[2]) const
   {
      if (header == VpHeader::Scene)  { out[0] = {k_scene, 2}; return 1; }
      if (header == VpHeader::View)   { out[0] = {k_viewPersp, 1}; out[1] = {k_viewAxes, 5}; return 2; }
      if (header == VpHeader::Render) { out[0] = {k_shading, 3}; out[1] = {k_fill, 3}; return 2; }

      return 0;
   }

   // The dropdown's left edge: the card centered under its header, clamped on-screen.
   float panelLeft(VpHeader header, float widthDip, float cardW) const
   {
      const D2D1_RECT_F hr = headerRect(static_cast<int>(header), widthDip);
      const float left = (hr.left + hr.right) * 0.5f - cardW * 0.5f;

      return (std::max)(k_edgeMargin, (std::min)(left, widthDip - cardW - k_edgeMargin));
   }

   // Lay one container's card + its stacked items, returning the y after it (+ gap).
   float addCard(PanelLayout& layout, const Span& span, float left, float top, float cardW) const
   {
      const float cardH = k_cardPad * 2.0f + span.count * k_itemH + (span.count - 1) * k_itemGap;
      layout.cards[layout.cardCount++] = {left, top, left + cardW, top + cardH};

      float y = top + k_cardPad;
      for (int i = 0; i < span.count; ++i, y += k_itemH + k_itemGap)
         layout.items[layout.itemCount++] = {{left + k_cardPad, y, left + k_cardPad + k_itemW, y + k_itemH}, span.items[i]};

      return top + cardH + k_cardGap;
   }

   PanelLayout buildPanel(VpHeader header, float widthDip) const
   {
      PanelLayout layout {};
      Span spans[2];
      const int count = containersFor(header, spans);

      const float cardW = k_cardPad * 2.0f + k_itemW;
      const float left  = panelLeft(header, widthDip, cardW);
      const float top   = headerRect(static_cast<int>(header), widthDip).bottom + k_panelGap;

      float y = top;
      for (int c = 0; c < count; ++c)
         y = addCard(layout, spans[c], left, y, cardW);

      layout.panel = {left, top, left + cardW, y - k_cardGap};
      return layout;
   }

   //
   // Hit testing
   //

   VpHeader headerAt(float x, float y, float widthDip) const
   {
      for (int slot = 0; slot < 3; ++slot)
         if (inside(headerRect(slot, widthDip), x, y))
            return static_cast<VpHeader>(slot);

      return VpHeader::None;
   }

   VpHit itemHit(const PanelLayout& layout, float x, float y) const
   {
      for (int i = 0; i < layout.itemCount; ++i)
         if (inside(layout.items[i].rect, x, y))
            return {VpHeader::None, layout.items[i].item, true};

      return {VpHeader::None, VpItem::None, inside(layout.panel, x, y)};
   }

   VpHit hitTest(float x, float y, float widthDip) const
   {
      if (!m_enabled)
         return {};

      const VpHeader header = headerAt(x, y, widthDip);
      if (header != VpHeader::None)
         return {header, VpItem::None, false};

      if (m_open == VpHeader::None)
         return {};

      return itemHit(buildPanel(m_open, widthDip), x, y);
   }

   //
   // State -> color
   //

   bool itemActive(VpItem item) const
   {
      if (item == VpItem::ShowGrid)   return m_state.showGrid;
      if (item == VpItem::ShowSkybox) return m_state.showSkybox;
      if (inRange(item, VpItem::ViewPerspective, VpItem::ViewBottom))
         return m_state.viewPreset == itemIndex(item) - itemIndex(VpItem::ViewPerspective);
      if (inRange(item, VpItem::ShadeLit, VpItem::ShadeLightingOnly))
         return m_state.shadingMode == itemIndex(item) - itemIndex(VpItem::ShadeLit);

      return m_state.fillMode == itemIndex(item) - itemIndex(VpItem::FillSolid);
   }

   D2D1_COLOR_F headerPlate(int slot, bool open, bool hover) const
   {
      if (open)  return withAlpha(k_accent[slot], 0.92f);
      if (hover) return withAlpha(k_accent[slot], 0.28f);

      return k_plateDark;
   }

   D2D1_COLOR_F itemPlate(int group, bool active, bool hover, bool press) const
   {
      if (active) return withAlpha(k_accent[group], press ? 1.0f : 0.92f);
      if (press)  return withAlpha(k_accent[group], 0.40f);
      if (hover)  return withAlpha(k_accent[group], 0.24f);

      return k_plateDark;
   }

   D2D1_COLOR_F itemInk(int group, bool active, bool hover) const
   {
      if (active) return k_iconActiveInk;
      if (hover)  return k_accent[group];

      return k_iconRest;
   }

   //
   // Direct2D primitives
   //

   winrt::com_ptr<ID2D1SolidColorBrush> makeBrush(ID2D1DeviceContext* d2d, const D2D1_COLOR_F& colour) const
   {
      winrt::com_ptr<ID2D1SolidColorBrush> brush;
      winrt::check_hresult(d2d->CreateSolidColorBrush(colour, brush.put()));

      return brush;
   }

   void fillRound(ID2D1DeviceContext* d2d, const D2D1_RECT_F& r, const D2D1_COLOR_F& c, float radius) const
   {
      d2d->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), makeBrush(d2d, c).get());
   }

   // An open (two-barb) arrow from tail to head -- the camera-direction marker.
   void arrow(ID2D1DeviceContext* d2d, ID2D1Brush* br, D2D1_POINT_2F tail, D2D1_POINT_2F head) const
   {
      d2d->DrawLine(tail, head, br, 1.8f);

      const float dx = head.x - tail.x, dy = head.y - tail.y;
      const float len = std::sqrt(dx * dx + dy * dy) + 1e-4f;
      const float ux = dx / len * k_arrowBarb, uy = dy / len * k_arrowBarb;

      d2d->DrawLine(head, {head.x - ux - uy, head.y - uy + ux}, br, 1.8f);
      d2d->DrawLine(head, {head.x - ux + uy, head.y - uy - ux}, br, 1.8f);
   }

   //
   // Icons -- header
   //

   void drawHeaderIcon(ID2D1DeviceContext* d2d, int slot, const D2D1_RECT_F& r, const D2D1_COLOR_F& ink) const
   {
      const D2D1_RECT_F b = inset(r, k_headerIconInsetX, k_headerIconInsetY);
      const auto br = makeBrush(d2d, ink);

      if (slot == 0) iconGlobe(d2d, b, br.get());
      else if (slot == 1) iconEye(d2d, b, br.get());
      else iconSphere(d2d, b, br.get(), ink);
   }

   void iconGlobe(ID2D1DeviceContext* d2d, const D2D1_RECT_F& b, ID2D1Brush* br) const
   {
      const D2D1_POINT_2F c = at(b, 0.5f, 0.5f);
      const float r = spanW(b) * 0.46f;

      d2d->DrawEllipse(D2D1::Ellipse(c, r, r), br, 1.5f);
      d2d->DrawEllipse(D2D1::Ellipse(c, r * 0.42f, r), br, 1.2f);
      d2d->DrawLine({c.x - r, c.y}, {c.x + r, c.y}, br, 1.2f);
   }

   void iconEye(ID2D1DeviceContext* d2d, const D2D1_RECT_F& b, ID2D1Brush* br) const
   {
      const D2D1_POINT_2F c = at(b, 0.5f, 0.5f);

      d2d->DrawEllipse(D2D1::Ellipse(c, spanW(b) * 0.5f, spanH(b) * 0.32f), br, 1.5f);
      d2d->FillEllipse(D2D1::Ellipse(c, spanW(b) * 0.16f, spanW(b) * 0.16f), br);
   }

   //
   // Icons -- Scene
   //

   bool drawSceneIcon(ID2D1DeviceContext* d2d, VpItem item, const D2D1_RECT_F& b, const D2D1_COLOR_F& ink) const
   {
      const auto br = makeBrush(d2d, ink);

      if (item == VpItem::ShowGrid)   { iconGrid(d2d, b, br.get()); return true; }
      if (item == VpItem::ShowSkybox) { iconSky(d2d, b, br.get()); return true; }

      return false;
   }

   void iconGrid(ID2D1DeviceContext* d2d, const D2D1_RECT_F& b, ID2D1Brush* br) const
   {
      const D2D1_RECT_F box = subRect(b, 0.05f, 0.05f, 0.95f, 0.95f);
      d2d->DrawRectangle(box, br, 1.5f);

      for (float f : {0.383f, 0.617f}) {
         d2d->DrawLine(at(box, f, 0.0f), at(box, f, 1.0f), br, 1.1f);
         d2d->DrawLine(at(box, 0.0f, f), at(box, 1.0f, f), br, 1.1f);
      }
   }

   void iconSky(ID2D1DeviceContext* d2d, const D2D1_RECT_F& b, ID2D1Brush* br) const
   {
      d2d->FillEllipse(D2D1::Ellipse(at(b, 0.5f, 0.40f), spanW(b) * 0.17f, spanW(b) * 0.17f), br);
      d2d->DrawLine(at(b, 0.0f, 0.80f), at(b, 1.0f, 0.80f), br, 1.6f);
      d2d->DrawLine(at(b, 0.5f, 0.02f), at(b, 0.5f, 0.13f), br, 1.3f);
      d2d->DrawLine(at(b, 0.86f, 0.16f), at(b, 0.95f, 0.07f), br, 1.3f);
   }

   //
   // Icons -- View
   //

   bool drawViewIcon(ID2D1DeviceContext* d2d, VpItem item, const D2D1_RECT_F& b, const D2D1_COLOR_F& ink) const
   {
      const auto br = makeBrush(d2d, ink);

      if (item == VpItem::ViewPerspective) { iconCube(d2d, b, br.get()); return true; }
      if (item == VpItem::ViewBack)        { iconDepth(d2d, b, br.get()); return true; }

      return drawAxisView(d2d, item, b, br.get());
   }

   // Top / Bottom / Left / Right: a small "screen" square with the camera arrow coming
   // in from the named side. The label strip names it; the arrow shows the direction.
   bool drawAxisView(ID2D1DeviceContext* d2d, VpItem item, const D2D1_RECT_F& b, ID2D1Brush* br) const
   {
      const int dir = axisDirection(item);
      if (dir < 0)
         return false;

      d2d->DrawRectangle(subRect(b, 0.32f, 0.32f, 0.68f, 0.68f), br, 1.6f);
      drawSideArrow(d2d, b, br, dir);
      return true;
   }

   int axisDirection(VpItem item) const
   {
      if (item == VpItem::ViewTop)    return 0;   // arrow descends
      if (item == VpItem::ViewBottom) return 1;   // arrow rises
      if (item == VpItem::ViewLeft)   return 2;   // arrow points right
      if (item == VpItem::ViewRight)  return 3;   // arrow points left

      return -1;
   }

   void drawSideArrow(ID2D1DeviceContext* d2d, const D2D1_RECT_F& b, ID2D1Brush* br, int dir) const
   {
      const D2D1_POINT_2F tails[4] {at(b, 0.5f, 0.0f), at(b, 0.5f, 1.0f), at(b, 0.0f, 0.5f), at(b, 1.0f, 0.5f)};
      const D2D1_POINT_2F heads[4] {at(b, 0.5f, 0.27f), at(b, 0.5f, 0.73f), at(b, 0.27f, 0.5f), at(b, 0.73f, 0.5f)};

      arrow(d2d, br, tails[dir], heads[dir]);
   }

   void iconCube(ID2D1DeviceContext* d2d, const D2D1_RECT_F& b, ID2D1Brush* br) const
   {
      const D2D1_RECT_F front = subRect(b, 0.04f, 0.34f, 0.64f, 0.94f);
      const float ox = spanW(b) * 0.30f, oy = -spanH(b) * 0.26f;

      d2d->DrawRectangle(front, br, 1.5f);
      d2d->DrawRectangle({front.left + ox, front.top + oy, front.right + ox, front.bottom + oy}, br, 1.5f);
      d2d->DrawLine({front.left, front.top}, {front.left + ox, front.top + oy}, br, 1.4f);
      d2d->DrawLine({front.right, front.top}, {front.right + ox, front.top + oy}, br, 1.4f);
      d2d->DrawLine({front.right, front.bottom}, {front.right + ox, front.bottom + oy}, br, 1.4f);
   }

   void iconDepth(ID2D1DeviceContext* d2d, const D2D1_RECT_F& b, ID2D1Brush* br) const
   {
      d2d->DrawRectangle(subRect(b, 0.08f, 0.08f, 0.60f, 0.60f), br, 1.3f);
      d2d->DrawRectangle(subRect(b, 0.40f, 0.40f, 0.92f, 0.92f), br, 1.7f);
   }

   //
   // Icons -- Render
   //

   bool drawRenderIcon(ID2D1DeviceContext* d2d, VpItem item, const D2D1_RECT_F& b, const D2D1_COLOR_F& ink) const
   {
      if (item == VpItem::ShadeLit)          { iconSphere(d2d, b, makeBrush(d2d, ink).get(), ink); return true; }
      if (item == VpItem::ShadeUnlit)        { iconFlatDisc(d2d, b, makeBrush(d2d, ink).get()); return true; }
      if (item == VpItem::ShadeLightingOnly) { iconCrescent(d2d, b, ink); return true; }
      if (item == VpItem::FillSolid)         { iconSolid(d2d, b, makeBrush(d2d, ink).get()); return true; }
      if (item == VpItem::FillWireframe)     { iconWire(d2d, b, makeBrush(d2d, ink).get()); return true; }

      iconPoints(d2d, b, makeBrush(d2d, ink).get());
      return true;
   }

   // A contrasting highlight tone: white on a dark (active) ink, near-black on a light one.
   D2D1_COLOR_F highlightFor(const D2D1_COLOR_F& ink) const
   {
      const float lum = ink.r * 0.30f + ink.g * 0.59f + ink.b * 0.11f;

      return lum < 0.5f ? D2D1_COLOR_F {0.96f, 0.97f, 1.0f, 0.95f} : D2D1_COLOR_F {0.12f, 0.13f, 0.16f, 0.85f};
   }

   void iconSphere(ID2D1DeviceContext* d2d, const D2D1_RECT_F& b, ID2D1Brush* br, const D2D1_COLOR_F& ink) const
   {
      const float r = spanW(b) * 0.44f;
      d2d->FillEllipse(D2D1::Ellipse(at(b, 0.5f, 0.5f), r, r), br);
      d2d->FillEllipse(D2D1::Ellipse(at(b, 0.36f, 0.34f), r * 0.30f, r * 0.30f), makeBrush(d2d, highlightFor(ink)).get());
   }

   void iconFlatDisc(ID2D1DeviceContext* d2d, const D2D1_RECT_F& b, ID2D1Brush* br) const
   {
      const float r = spanW(b) * 0.44f;
      d2d->DrawEllipse(D2D1::Ellipse(at(b, 0.5f, 0.5f), r, r), br, 1.7f);
   }

   void iconCrescent(ID2D1DeviceContext* d2d, const D2D1_RECT_F& b, const D2D1_COLOR_F& ink) const
   {
      const float r = spanW(b) * 0.44f;
      d2d->FillEllipse(D2D1::Ellipse(at(b, 0.5f, 0.5f), r, r), makeBrush(d2d, ink).get());
      d2d->FillEllipse(D2D1::Ellipse(at(b, 0.66f, 0.42f), r * 0.86f, r * 0.86f), makeBrush(d2d, highlightFor(ink)).get());
   }

   void iconSolid(ID2D1DeviceContext* d2d, const D2D1_RECT_F& b, ID2D1Brush* br) const
   {
      d2d->FillRoundedRectangle(D2D1::RoundedRect(subRect(b, 0.12f, 0.12f, 0.88f, 0.88f), 3.0f, 3.0f), br);
   }

   void iconWire(ID2D1DeviceContext* d2d, const D2D1_RECT_F& b, ID2D1Brush* br) const
   {
      const D2D1_POINT_2F a = at(b, 0.5f, 0.08f), l = at(b, 0.06f, 0.92f), r = at(b, 0.94f, 0.92f);
      d2d->DrawLine(a, l, br, 1.6f);
      d2d->DrawLine(l, r, br, 1.6f);
      d2d->DrawLine(r, a, br, 1.6f);
      d2d->DrawLine(a, at(b, 0.5f, 0.92f), br, 1.2f);   // an interior edge -- the wire look
   }

   void iconPoints(ID2D1DeviceContext* d2d, const D2D1_RECT_F& b, ID2D1Brush* br) const
   {
      for (float fy : {0.22f, 0.5f, 0.78f})
         for (float fx : {0.22f, 0.5f, 0.78f})
            d2d->FillEllipse(D2D1::Ellipse(at(b, fx, fy), k_dotRadius, k_dotRadius), br);
   }

   void drawIcon(ID2D1DeviceContext* d2d, VpItem item, const D2D1_RECT_F& rect, const D2D1_COLOR_F& ink) const
   {
      const D2D1_RECT_F b = inset(rect, k_itemIconInset, k_itemIconInset);

      if (drawSceneIcon(d2d, item, b, ink)) return;
      if (drawViewIcon(d2d, item, b, ink)) return;
      drawRenderIcon(d2d, item, b, ink);
   }

   //
   // Painting
   //

   void drawHeader(ID2D1DeviceContext* d2d, int slot, float widthDip) const
   {
      const D2D1_RECT_F r = headerRect(slot, widthDip);
      if (!m_enabled) {
         fillRound(d2d, r, withAlpha(k_plateDark, 0.40f), k_headerRadius);
         drawHeaderIcon(d2d, slot, r, k_disabledInk);
         return;
      }

      const bool open  = m_open == static_cast<VpHeader>(slot);
      const bool hover = m_hover.header == static_cast<VpHeader>(slot);
      fillRound(d2d, r, headerPlate(slot, open, hover), k_headerRadius);
      drawHeaderIcon(d2d, slot, r, open ? k_iconActiveInk : k_accent[slot]);
   }

   void drawItem(ID2D1DeviceContext* d2d, const PanelLayout::Entry& entry) const
   {
      const int  group  = groupOf(entry.item);
      const bool active = itemActive(entry.item);
      const bool hover  = m_hover.item == entry.item;
      const bool press  = m_pressed.item == entry.item;

      fillRound(d2d, entry.rect, itemPlate(group, active, hover, press), k_itemRadius);
      drawIcon(d2d, entry.item, entry.rect, itemInk(group, active, hover));
   }

   // The on-screen width of one label in the cached format -- so the pill fits any name.
   float measureLabel(IDWriteFactory* dwrite, const std::wstring& text) const
   {
      winrt::com_ptr<IDWriteTextLayout> layout;
      winrt::check_hresult(dwrite->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()),
         m_labelFormat.get(), 4096.0f, k_labelHeight, layout.put()));

      DWRITE_TEXT_METRICS metrics {};
      winrt::check_hresult(layout->GetMetrics(&metrics));
      return metrics.width;
   }

   // A pill of the text width (+ padding) centered under the dropdown, clamped on-screen so
   // a long name never runs off either edge.
   D2D1_RECT_F labelBar(float textW, const PanelLayout& layout, float widthDip) const
   {
      const float barW   = (std::min)(textW + k_labelPad * 2.0f, widthDip - 2.0f * k_edgeMargin);
      const float centre = (layout.panel.left + layout.panel.right) * 0.5f;
      const float left   = (std::max)(k_edgeMargin, (std::min)(centre - barW * 0.5f, widthDip - barW - k_edgeMargin));

      return {left, layout.panel.bottom + 6.0f, left + barW, layout.panel.bottom + 6.0f + k_labelHeight};
   }

   // The hovered item's localized name in a pill under the dropdown, sized to the text so
   // long names ("Show Skybox", "Lighting Only", ...) fit. Icons stay text-free.
   void drawLabel(ID2D1DeviceContext* d2d, IDWriteFactory* dwrite, const PanelLayout& layout, float widthDip) const
   {
      if (m_hoverLabel.empty() || m_hover.item == VpItem::None)
         return;

      const D2D1_RECT_F bar = labelBar(measureLabel(dwrite, m_hoverLabel), layout, widthDip);
      fillRound(d2d, bar, withAlpha(k_panelBg, 0.88f), 6.0f);
      d2d->DrawText(m_hoverLabel.c_str(), static_cast<UINT32>(m_hoverLabel.size()), m_labelFormat.get(), bar, makeBrush(d2d, k_iconRest).get());
   }

   void drawPanel(ID2D1DeviceContext* d2d, IDWriteFactory* dwrite, float widthDip) const
   {
      const PanelLayout layout = buildPanel(m_open, widthDip);

      for (int c = 0; c < layout.cardCount; ++c)
         fillRound(d2d, layout.cards[c], k_panelBg, k_cardRadius);

      for (int i = 0; i < layout.itemCount; ++i)
         drawItem(d2d, layout.items[i]);

      drawLabel(d2d, dwrite, layout, widthDip);
   }

   void draw(ID2D1DeviceContext* d2d, IDWriteFactory* dwrite, float widthDip)
   {
      ensureFormats(dwrite);

      for (int slot = 0; slot < 3; ++slot)
         drawHeader(d2d, slot, widthDip);

      if (m_enabled && m_open != VpHeader::None)
         drawPanel(d2d, dwrite, widthDip);
   }
};


// -----------------------------------------------------------------------------
// OViewportControls Implementation
// -----------------------------------------------------------------------------
OViewportControls::OViewportControls() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OViewportControls::~OViewportControls() noexcept = default;
// -----------------------------------------------------------------------------
void OViewportControls::setEnabled(bool enabled)
{
   m_pImpl->m_enabled = enabled;
   if (!enabled)
      m_pImpl->m_open = VpHeader::None;
}
// -----------------------------------------------------------------------------
void OViewportControls::setState(const VpState& state)
{
   m_pImpl->m_state = state;
}
// -----------------------------------------------------------------------------
void OViewportControls::setOpenHeader(VpHeader header)
{
   m_pImpl->m_open = header;
}
// -----------------------------------------------------------------------------
VpHeader OViewportControls::openHeader(void) const
{
   return m_pImpl->m_open;
}
// -----------------------------------------------------------------------------
void OViewportControls::setHovered(const VpHit& hit)
{
   m_pImpl->m_hover = hit;
}
// -----------------------------------------------------------------------------
void OViewportControls::setPressed(const VpHit& hit)
{
   m_pImpl->m_pressed = hit;
}
// -----------------------------------------------------------------------------
void OViewportControls::setHoverLabel(const std::wstring& label)
{
   m_pImpl->m_hoverLabel = label;
}
// -----------------------------------------------------------------------------
VpHit OViewportControls::hitTest(float xDip, float yDip, float widthDip) const
{
   return m_pImpl->hitTest(xDip, yDip, widthDip);
}
// -----------------------------------------------------------------------------
void OViewportControls::draw(ID2D1DeviceContext* context, IDWriteFactory* dwrite, float widthDip)
{
   m_pImpl->draw(context, dwrite, widthDip);
}
// -----------------------------------------------------------------------------
