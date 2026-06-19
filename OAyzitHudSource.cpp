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
#include "OAyzitHudSource.hpp"

#include "framework/Graphics/Overlay/OAxisGizmo.hpp"

#include <d2d1_1.h>
#include <dwrite.h>

#include <format>
#include <mutex>
#include <utility>   // std::move for the commit-or-nothing format publish

using namespace ayzit::Viewport;


// -----------------------------------------------------------------------------
// OAyzitHudSource::Impl Definition
// -----------------------------------------------------------------------------
struct OAyzitHudSource::Impl
{
   std::wstring m_modelName;
   std::wstring m_modelStats;
   bool         m_showFps {true};
   bool         m_showModelInfo {true};
   bool         m_modelLoaded {false};
   float        m_dpiScale {1.0f};
   double       m_renderFps {0.0};   // the renderer's actual frame rate (capped to refresh when vsync on)

   // The host writes the HUD state (setters, UI thread) while the render thread reads it in
   // drawHud (compose) -- so every public method below takes this lock. Held across the whole
   // draw; the UI setters are cheap, so the brief block is invisible. mutable: const queries lock too.
   mutable std::mutex m_mutex;

   DirectX::XMFLOAT4X4 m_view {1.0f, 0.0f, 0.0f, 0.0f,
                               0.0f, 1.0f, 0.0f, 0.0f,
                               0.0f, 0.0f, 1.0f, 0.0f,
                               0.0f, 0.0f, 0.0f, 1.0f};

   anka::Graphics::Overlay::OAxisGizmo      m_gizmo;
   anka::Graphics::Overlay::OCaptionButtons m_caption;
   anka::Graphics::Overlay::OViewportControls m_controls;

   winrt::com_ptr<IDWriteTextFormat> m_fpsFormat;     // device-independent -- cached
   winrt::com_ptr<IDWriteTextFormat> m_nameFormat;
   winrt::com_ptr<IDWriteTextFormat> m_statsFormat;

   // The HUD accent (ice cyan): the FPS readout color, mirrored onto the buttons
   // (fully opaque, so the FPS text and the caption glyphs are the exact same color).
   static constexpr D2D1_COLOR_F k_accent {0.42f, 0.82f, 0.92f, 1.0f};

   // The empty-viewport backdrop (no model loaded): a neutral light gray, the
   // studio-gray look of a DCC viewport (Unreal Engine 5), replacing the black void.
   static constexpr D2D1_COLOR_F k_emptyBg {0.62f, 0.64f, 0.67f, 1.0f};

   // Layout, all in DIPs (the draw runs under a DPI-scale transform).
   static constexpr float k_margin {18.0f};
   static constexpr float k_fpsHeight {32.0f};
   static constexpr float k_nameHeight {21.0f};
   static constexpr float k_fpsGap {4.0f};        // FPS readout -> info block
   static constexpr float k_infoGap {2.0f};       // file name -> stats
   static constexpr float k_statsHeight {248.0f}; // generous bound: the count lines + the per-slot texture breakdown
   static constexpr float k_gizmoRadius {30.0f};

   Impl()
   {
      m_caption.setAccent(k_accent.r, k_accent.g, k_accent.b);
   }

   void makeFormat(IDWriteFactory* dwrite, const wchar_t* family, DWRITE_FONT_WEIGHT weight,
                   float size, winrt::com_ptr<IDWriteTextFormat>& out) const
   {
      winrt::check_hresult(dwrite->CreateTextFormat(family, nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
         DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", out.put()));
   }

   // Commit-or-nothing: build all three formats into locals first, then publish
   // them together. If one CreateTextFormat throws mid-build (e.g. a missing
   // font family under memory pressure) the members stay null and the next frame
   // retries cleanly -- a one-format-checked guard would have left m_nameFormat /
   // m_statsFormat null and fed them to DrawText.
   void ensureFormats(IDWriteFactory* dwrite)
   {
      if (m_fpsFormat && m_nameFormat && m_statsFormat)
         return;

      winrt::com_ptr<IDWriteTextFormat> fps, name, stats;
      makeFormat(dwrite, L"Consolas", DWRITE_FONT_WEIGHT_BOLD, 25.0f, fps);
      makeFormat(dwrite, L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, 15.0f, name);
      makeFormat(dwrite, L"Segoe UI", DWRITE_FONT_WEIGHT_NORMAL, 12.5f, stats);

      m_fpsFormat = std::move(fps);
      m_nameFormat = std::move(name);
      m_statsFormat = std::move(stats);
   }

   winrt::com_ptr<ID2D1SolidColorBrush> makeBrush(ID2D1DeviceContext* d2d, const D2D1_COLOR_F& colour) const
   {
      winrt::com_ptr<ID2D1SolidColorBrush> brush;
      winrt::check_hresult(d2d->CreateSolidColorBrush(colour, brush.put()));

      return brush;
   }

   void drawText(ID2D1DeviceContext* d2d, const std::wstring& text, IDWriteTextFormat* format,
                 const D2D1_RECT_F& box, const D2D1_COLOR_F& colour) const
   {
      drawHalo(d2d, text, format, box);

      const auto brush = makeBrush(d2d, colour);
      d2d->DrawText(text.c_str(), static_cast<UINT32>(text.size()), format, box, brush.get());
   }

   // A dark outline behind the (light/cyan) HUD ink so it stays legible on any
   // backdrop -- the gray empty viewport, a bright sky, or a dark scene.
   void drawHalo(ID2D1DeviceContext* d2d, const std::wstring& text, IDWriteTextFormat* format, const D2D1_RECT_F& box) const
   {
      const auto halo = makeBrush(d2d, D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.55f));
      constexpr float d {1.0f};

      for (const D2D1_POINT_2F o : {D2D1_POINT_2F {-d, -d}, {d, -d}, {-d, d}, {d, d}})
         d2d->DrawText(text.c_str(), static_cast<UINT32>(text.size()), format,
            {box.left + o.x, box.top + o.y, box.right + o.x, box.bottom + o.y}, halo.get());
   }

   void drawFps(ID2D1DeviceContext* d2d, float widthDip) const
   {
      const std::wstring text {std::format(L"{:.0f} FPS", m_renderFps)};
      const D2D1_RECT_F box {k_margin, k_margin, widthDip - k_margin, k_margin + k_fpsHeight};

      drawText(d2d, text, m_fpsFormat.get(), box, k_accent);
   }

   // The file name, then the stats block, stacked under the FPS readout (or at the
   // top margin when the FPS overlay is off).
   void drawModelInfo(ID2D1DeviceContext* d2d, float widthDip) const
   {
      const float top {k_margin + (m_showFps ? k_fpsHeight + k_fpsGap : 0.0f)};

      const D2D1_RECT_F nameBox {k_margin, top, widthDip - k_margin, top + k_nameHeight};
      drawText(d2d, m_modelName, m_nameFormat.get(), nameBox, D2D1::ColorF(0.97f, 0.90f, 0.92f, 0.96f));

      const D2D1_RECT_F statsBox {k_margin, top + k_nameHeight + k_infoGap, widthDip - k_margin, top + k_statsHeight};
      drawText(d2d, m_modelStats, m_statsFormat.get(), statsBox, D2D1::ColorF(0.78f, 0.84f, 0.92f, 0.88f));
   }

   void drawGizmo(ID2D1DeviceContext* d2d, IDWriteFactory* dwrite, float heightDip)
   {
      const float cx {k_margin + k_gizmoRadius};
      const float cy {heightDip - k_margin - k_gizmoRadius};

      m_gizmo.draw(d2d, dwrite, m_view, cx, cy, k_gizmoRadius);
   }

   // With no model loaded the renderer's skybox reads as a black void; paint a neutral
   // studio gray over the whole viewport instead, the empty-state backdrop.
   void drawEmptyBackground(ID2D1DeviceContext* d2d, float widthDip, float heightDip) const
   {
      d2d->FillRectangle(D2D1_RECT_F {0.0f, 0.0f, widthDip, heightDip}, makeBrush(d2d, k_emptyBg).get());
   }

   void paint(ID2D1DeviceContext* d2d, IDWriteFactory* dwrite, float widthDip, float heightDip)
   {
      if (!m_modelLoaded)
         drawEmptyBackground(d2d, widthDip, heightDip);

      if (m_showFps)
         drawFps(d2d, widthDip);

      if (m_showModelInfo && m_modelLoaded)
         drawModelInfo(d2d, widthDip);

      if (m_modelLoaded)
         drawGizmo(d2d, dwrite, heightDip);

      m_controls.draw(d2d, dwrite, widthDip);  // viewport menu: always shown (grayed pre-model)
      m_caption.draw(d2d, dwrite, widthDip);   // window buttons: always shown
   }

   // The compositor's target is a pixel-sized D2D bitmap at 96 DPI, so width/height
   // arrive in pixels. Lay the HUD out in DIPs under a DPI-scale transform so fonts
   // and the gizmo keep their intended size and stay crisp; the prior transform is
   // always restored (even on a failed draw) so the next frame's scene blit is
   // untouched.
   void drawHud(ID2D1DeviceContext* d2d, IDWriteFactory* dwrite, float widthPx, float heightPx)
   {
      D2D1_MATRIX_3X2_F prior;
      d2d->GetTransform(&prior);
      d2d->SetTransform(D2D1::Matrix3x2F::Scale(m_dpiScale, m_dpiScale));

      paintGuarded(d2d, dwrite, widthPx / m_dpiScale, heightPx / m_dpiScale);

      d2d->SetTransform(prior);
   }

   // A failed brush/format (e.g. a device-removed frame) drops this HUD frame rather
   // than escaping into the compositor's compose pass, which is not exception-guarded
   // around its acquire/BeginDraw pair. EndDraw still surfaces the real device state.
   void paintGuarded(ID2D1DeviceContext* d2d, IDWriteFactory* dwrite, float widthDip, float heightDip)
   {
      try {
         ensureFormats(dwrite);
         paint(d2d, dwrite, widthDip, heightDip);
      } catch (const winrt::hresult_error&) {
      }
   }
};


// -----------------------------------------------------------------------------
// OAyzitHudSource Implementation
// -----------------------------------------------------------------------------
OAyzitHudSource::OAyzitHudSource() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OAyzitHudSource::~OAyzitHudSource() noexcept = default;
// -----------------------------------------------------------------------------
void OAyzitHudSource::setModelInfo(const std::wstring& name, const std::wstring& stats)
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   m_pImpl->m_modelName = name;
   m_pImpl->m_modelStats = stats;
}
// -----------------------------------------------------------------------------
void OAyzitHudSource::setModelLoaded(bool loaded)
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   m_pImpl->m_modelLoaded = loaded;
   m_pImpl->m_controls.setEnabled(loaded);   // the viewport menu goes live with the model
}
// -----------------------------------------------------------------------------
void OAyzitHudSource::setShowFps(bool show)
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   m_pImpl->m_showFps = show;
}
// -----------------------------------------------------------------------------
void OAyzitHudSource::setShowModelInfo(bool show)
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   m_pImpl->m_showModelInfo = show;
}
// -----------------------------------------------------------------------------
void OAyzitHudSource::setRenderFps(double fps)
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   m_pImpl->m_renderFps = fps;
}
// -----------------------------------------------------------------------------
void OAyzitHudSource::setViewOrientation(const DirectX::XMFLOAT4X4& view)
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   m_pImpl->m_view = view;
}
// -----------------------------------------------------------------------------
void OAyzitHudSource::setDpiScale(float scale)
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   m_pImpl->m_dpiScale = scale > 0.0f ? scale : 1.0f;
}
// -----------------------------------------------------------------------------
void OAyzitHudSource::setCaptionHover(anka::Graphics::Overlay::CaptionButton button)
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   m_pImpl->m_caption.setHovered(button);
}
// -----------------------------------------------------------------------------
void OAyzitHudSource::setCaptionPressed(anka::Graphics::Overlay::CaptionButton button)
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   m_pImpl->m_caption.setPressed(button);
}
// -----------------------------------------------------------------------------
void OAyzitHudSource::setCaptionMaximized(bool maximized)
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   m_pImpl->m_caption.setMaximized(maximized);
}
// -----------------------------------------------------------------------------
anka::Graphics::Overlay::CaptionButton OAyzitHudSource::captionAt(float xDip, float yDip, float widthDip) const
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   return m_pImpl->m_caption.hitTest(xDip, yDip, widthDip);
}
// -----------------------------------------------------------------------------
void OAyzitHudSource::setViewportControlState(const anka::Graphics::Overlay::VpState& state)
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   m_pImpl->m_controls.setState(state);
}
// -----------------------------------------------------------------------------
void OAyzitHudSource::setViewportOpenHeader(anka::Graphics::Overlay::VpHeader header)
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   m_pImpl->m_controls.setOpenHeader(header);
}
// -----------------------------------------------------------------------------
anka::Graphics::Overlay::VpHeader OAyzitHudSource::viewportOpenHeader(void) const
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   return m_pImpl->m_controls.openHeader();
}
// -----------------------------------------------------------------------------
void OAyzitHudSource::setViewportControlHover(const anka::Graphics::Overlay::VpHit& hit)
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   m_pImpl->m_controls.setHovered(hit);
}
// -----------------------------------------------------------------------------
void OAyzitHudSource::setViewportControlPressed(const anka::Graphics::Overlay::VpHit& hit)
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   m_pImpl->m_controls.setPressed(hit);
}
// -----------------------------------------------------------------------------
void OAyzitHudSource::setViewportControlHoverLabel(const std::wstring& label)
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   m_pImpl->m_controls.setHoverLabel(label);
}
// -----------------------------------------------------------------------------
anka::Graphics::Overlay::VpHit OAyzitHudSource::viewportControlAt(float xDip, float yDip, float widthDip) const
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   return m_pImpl->m_controls.hitTest(xDip, yDip, widthDip);
}
// -----------------------------------------------------------------------------
void OAyzitHudSource::drawHud(ID2D1DeviceContext* context, IDWriteFactory* dwrite, float widthPx, float heightPx)
{
   const std::lock_guard<std::mutex> lock {m_pImpl->m_mutex};
   m_pImpl->drawHud(context, dwrite, widthPx, heightPx);
}
// -----------------------------------------------------------------------------
