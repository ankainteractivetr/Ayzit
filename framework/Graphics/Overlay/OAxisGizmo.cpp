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
#include "OAxisGizmo.hpp"

#include <d2d1_1.h>
#include <dwrite.h>

#include <algorithm>
#include <array>

using namespace anka::Graphics::Overlay;
using namespace DirectX;


namespace
{
   // One projected axis tip: where it lands on screen, how deep it sits (view-space
   // z, larger = farther from the eye, used for back-to-front ordering), its color,
   // and the letter to stamp on it — only the positive arms carry a label.
   struct AxisTip
   {
      D2D1_POINT_2F point {};
      float         depth {0.0f};
      D2D1_COLOR_F  colour {};
      wchar_t       label {0};
      bool          positive {false};
   };

   constexpr float k_lineWidth {2.0f};
   constexpr float k_tipRadius {7.0f};
   constexpr float k_stubRadius {3.5f};
   constexpr float k_labelHalf {8.0f};

   // The three axis hues — the DCC convention: X red, Y green, Z blue.
   constexpr D2D1_COLOR_F k_axisColour[3] {
      {0.91f, 0.30f, 0.34f, 1.0f},
      {0.49f, 0.78f, 0.32f, 1.0f},
      {0.34f, 0.58f, 0.96f, 1.0f}};

   XMFLOAT3 unitAxis(int axis, float sign)
   {
      return {axis == 0 ? sign : 0.0f, axis == 1 ? sign : 0.0f, axis == 2 ? sign : 0.0f};
   }

   D2D1_COLOR_F dim(const D2D1_COLOR_F& colour, float factor)
   {
      return {colour.r * factor, colour.g * factor, colour.b * factor, colour.a};
   }
}


// -----------------------------------------------------------------------------
// OAxisGizmo::Impl Definition
// -----------------------------------------------------------------------------
struct OAxisGizmo::Impl
{
   winrt::com_ptr<IDWriteTextFormat> m_labelFormat;   // device-independent -- cached

   void ensureFormat(IDWriteFactory* dwrite)
   {
      if (m_labelFormat)
         return;

      winrt::check_hresult(dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD,
         DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 11.0f, L"en-us", m_labelFormat.put()));
      m_labelFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
      m_labelFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
   }

   winrt::com_ptr<ID2D1SolidColorBrush> makeBrush(ID2D1DeviceContext* d2d, const D2D1_COLOR_F& colour) const
   {
      winrt::com_ptr<ID2D1SolidColorBrush> brush;
      winrt::check_hresult(d2d->CreateSolidColorBrush(colour, brush.put()));

      return brush;
   }

   // Rotate a world direction into view space. The view matrix is row-vector
   // (DirectXMath), so a direction maps as dir * upper-3x3 — exactly TransformNormal.
   XMFLOAT3 viewDirection(const XMFLOAT4X4& view, const XMFLOAT3& axis) const
   {
      XMFLOAT3 out;
      XMStoreFloat3(&out, XMVector3TransformNormal(XMLoadFloat3(&axis), XMLoadFloat4x4(&view)));

      return out;
   }

   // Project one signed world axis to a screen tip. View space is left-handed
   // (+x right, +y up, +z into the screen), so screen y flips and z is the depth.
   AxisTip project(const XMFLOAT4X4& view, int axis, float sign, float cx, float cy, float r) const
   {
      const XMFLOAT3 dir {viewDirection(view, unitAxis(axis, sign))};

      AxisTip tip;
      tip.point    = {cx + dir.x * r, cy - dir.y * r};
      tip.depth    = dir.z;
      tip.positive = sign > 0.0f;
      tip.colour   = tip.positive ? k_axisColour[axis] : dim(k_axisColour[axis], 0.55f);
      tip.label    = tip.positive ? static_cast<wchar_t>(L"XYZ"[axis]) : L'\0';
      return tip;
   }

   std::array<AxisTip, 6> projectAll(const XMFLOAT4X4& view, float cx, float cy, float r) const
   {
      std::array<AxisTip, 6> tips {};

      int next {0};
      for (int axis = 0; axis < 3; ++axis)
         for (const float sign : {1.0f, -1.0f})
            tips[next++] = project(view, axis, sign, cx, cy, r);

      return tips;
   }

   // A positive arm: a colored stem to a filled disc carrying the axis letter.
   void drawArm(ID2D1DeviceContext* d2d, const AxisTip& tip, D2D1_POINT_2F centre) const
   {
      const auto brush = makeBrush(d2d, tip.colour);
      d2d->DrawLine(centre, tip.point, brush.get(), k_lineWidth);
      d2d->FillEllipse(D2D1::Ellipse(tip.point, k_tipRadius, k_tipRadius), brush.get());

      drawLabel(d2d, tip);
   }

   void drawLabel(ID2D1DeviceContext* d2d, const AxisTip& tip) const
   {
      const wchar_t text[2] {tip.label, L'\0'};
      const auto brush = makeBrush(d2d, D2D1::ColorF(0.05f, 0.06f, 0.09f, 1.0f));   // ink on the bright disc

      const D2D1_RECT_F box {tip.point.x - k_labelHalf, tip.point.y - k_labelHalf,
                             tip.point.x + k_labelHalf, tip.point.y + k_labelHalf};
      d2d->DrawText(text, 1, m_labelFormat.get(), box, brush.get());
   }

   // A negative arm: just a small hollow ring, the unobtrusive far-side marker.
   void drawStub(ID2D1DeviceContext* d2d, const AxisTip& tip) const
   {
      const auto brush = makeBrush(d2d, tip.colour);
      d2d->DrawEllipse(D2D1::Ellipse(tip.point, k_stubRadius, k_stubRadius), brush.get(), 1.5f);
   }

   void drawTip(ID2D1DeviceContext* d2d, const AxisTip& tip, D2D1_POINT_2F centre) const
   {
      if (tip.positive)
         drawArm(d2d, tip, centre);
      else
         drawStub(d2d, tip);
   }

   void draw(ID2D1DeviceContext* d2d, IDWriteFactory* dwrite, const XMFLOAT4X4& view, float cx, float cy, float r)
   {
      ensureFormat(dwrite);

      std::array<AxisTip, 6> tips {projectAll(view, cx, cy, r)};
      std::sort(tips.begin(), tips.end(), [](const AxisTip& a, const AxisTip& b) { return a.depth > b.depth; });

      for (const AxisTip& tip : tips)
         drawTip(d2d, tip, D2D1_POINT_2F {cx, cy});
   }
};


// -----------------------------------------------------------------------------
// OAxisGizmo Implementation
// -----------------------------------------------------------------------------
OAxisGizmo::OAxisGizmo() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OAxisGizmo::~OAxisGizmo() noexcept = default;
// -----------------------------------------------------------------------------
void OAxisGizmo::draw(ID2D1DeviceContext* context, IDWriteFactory* dwrite,
                      const DirectX::XMFLOAT4X4& view, float centreX, float centreY, float radius)
{
   m_pImpl->draw(context, dwrite, view, centreX, centreY, radius);
}
// -----------------------------------------------------------------------------
