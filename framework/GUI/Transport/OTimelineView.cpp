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
#include "OTimelineView.hpp"
#include "framework/Core/Object/ObjectIdentity.hpp"

#include <winrt/Windows.UI.h>
#include <winrt/Microsoft.UI.Input.h>   // PointerPoint::Position() — not pulled by the pch

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

using anka::Core::Object::ObjectIdentity;

using winrt::Windows::Foundation::IInspectable;
using winrt::Windows::UI::Color;
using winrt::Microsoft::UI::Colors;
using winrt::Microsoft::UI::Xaml::CornerRadius;
using winrt::Microsoft::UI::Xaml::FrameworkElement;
using winrt::Microsoft::UI::Xaml::HorizontalAlignment;
using winrt::Microsoft::UI::Xaml::SizeChangedEventArgs;
using winrt::Microsoft::UI::Xaml::Thickness;
using winrt::Microsoft::UI::Xaml::UIElement;
using winrt::Microsoft::UI::Xaml::VerticalAlignment;
using winrt::Microsoft::UI::Xaml::Visibility;
using winrt::Microsoft::UI::Xaml::Controls::Border;
using winrt::Microsoft::UI::Xaml::Controls::Canvas;
using winrt::Microsoft::UI::Xaml::Controls::TextBlock;
using winrt::Microsoft::UI::Xaml::Input::PointerRoutedEventArgs;
using winrt::Microsoft::UI::Xaml::Media::FontFamily;
using winrt::Microsoft::UI::Xaml::Media::SolidColorBrush;

// Alias the XAML shape: the bare name 'Rectangle' collides with the GDI
// Rectangle() function dragged in by <windows.h>, hiding the type.
using XamlRect = winrt::Microsoft::UI::Xaml::Shapes::Rectangle;

using namespace anka::GUI::Transport;

namespace
{
   // Ruler band (frame labels + tick stems) over a track band (fill + playhead).
   constexpr double k_rulerHeight   {13.0};
   constexpr double k_inset         {1.0};    // keep the end ticks / playhead on-canvas
   constexpr double k_minLabelPx    {42.0};   // floor on the gap between frame labels
   constexpr double k_playheadWidth {1.5};
   constexpr double k_flagWidth     {34.0};
   constexpr double k_flagHeight    {13.0};
   constexpr double k_labelCharPx   {5.6};    // ~width of a 9 px Consolas digit, for fit tests

   double clamp01(double value)
   {
      return std::clamp(value, 0.0, 1.0);
   }

   // The smallest "nice" 1-2-5 × 10ⁿ value at or above the requested frame gap, so
   // labels land on round frame numbers instead of arbitrary ones.
   double niceFrameStep(double minimum)
   {
      const double exponent = std::floor(std::log10((std::max)(1.0, minimum)));
      const double decade    = std::pow(10.0, exponent);

      for (const double multiple : {1.0, 2.0, 5.0})
         if (decade * multiple >= minimum)
            return decade * multiple;

      return decade * 10.0;
   }
}

// -----------------------------------------------------------------------------
// OTimelineView::Impl Definition
// -----------------------------------------------------------------------------
struct OTimelineView::Impl
{
   ObjectIdentity m_identity;

   Canvas        m_canvas {nullptr};
   TimelineTheme m_theme  {};
   TimelineRange m_range  {};
   double        m_position {0.0};

   SeekObserver       m_onSeek;
   ScrubStateObserver m_onScrub;
   bool               m_scrubbing {false};

   // The long-lived shapes nudged each tick (re-made on every rebuild).
   XamlRect  m_playedFill {nullptr};
   XamlRect  m_playhead   {nullptr};
   Border    m_flag       {nullptr};
   TextBlock m_flagText   {nullptr};

   UIElement::PointerPressed_revoker     m_pressed {};
   UIElement::PointerMoved_revoker       m_moved {};
   UIElement::PointerReleased_revoker    m_released {};
   UIElement::PointerCaptureLost_revoker m_captureLost {};
   UIElement::PointerCanceled_revoker    m_canceled {};
   FrameworkElement::SizeChanged_revoker m_sizeChanged {};

   explicit Impl(const std::wstring& objectName) :
      m_identity {objectName}
   {}

   void attach(const Canvas& host)
   {
      m_canvas = host;
      m_canvas.Background(SolidColorBrush {Colors::Transparent()});   // make the whole area hit-testable
      hookEvents();
      rebuild();
   }

   void hookEvents(void)
   {
      m_pressed     = m_canvas.PointerPressed(winrt::auto_revoke, {this, &Impl::onPointerPressed});
      m_moved       = m_canvas.PointerMoved(winrt::auto_revoke, {this, &Impl::onPointerMoved});
      m_released    = m_canvas.PointerReleased(winrt::auto_revoke, {this, &Impl::onPointerReleased});
      m_captureLost = m_canvas.PointerCaptureLost(winrt::auto_revoke, {this, &Impl::onPointerEnd});
      m_canceled    = m_canvas.PointerCanceled(winrt::auto_revoke, {this, &Impl::onPointerEnd});
      m_sizeChanged = m_canvas.SizeChanged(winrt::auto_revoke, {this, &Impl::onSizeChanged});
   }

   // ── Geometry helpers ────────────────────────────────────────────────────────

   double canvasWidth(void) const
   {
      const double actual = m_canvas ? m_canvas.ActualWidth() : 0.0;
      if (actual > 0.0)
         return actual;

      const double declared = m_canvas ? m_canvas.Width() : 0.0;
      return std::isnan(declared) ? 0.0 : declared;
   }

   double canvasHeight(void) const
   {
      const double actual = m_canvas ? m_canvas.ActualHeight() : 0.0;
      if (actual > 0.0)
         return actual;

      const double declared = m_canvas ? m_canvas.Height() : 0.0;
      return std::isnan(declared) ? 0.0 : declared;
   }

   double usableWidth(void) const
   {
      return (std::max)(1.0, canvasWidth() - 2.0 * k_inset);
   }

   double frameCount(void) const
   {
      return std::round(m_range.totalFrames);
   }

   bool hasFrames(void) const
   {
      return frameCount() >= 1.0 && canvasWidth() > 1.0;
   }

   // The x of a normalized position, and of a given frame, on the same scale.
   double positionX(double normalized) const
   {
      return k_inset + clamp01(normalized) * usableWidth();
   }

   double frameX(double frame) const
   {
      return k_inset + (frame / frameCount()) * usableWidth();
   }

   // ── Static geometry (rebuilt only on range / theme / size change) ────────────

   void rebuild(void)
   {
      if (!m_canvas)
         return;

      m_canvas.Children().Clear();
      addWell();
      addPlayedFill();   // behind the ruler so ticks read over the tint
      addRuler();
      addPlayhead();     // over the ruler
      addFlag();
      applyPosition();
   }

   void addWell(void)
   {
      const XamlRect well {makeRect(canvasWidth(), canvasHeight(), m_theme.well)};
      well.RadiusX(4.0);
      well.RadiusY(4.0);
      well.Stroke(brush(m_theme.wellBorder));
      well.StrokeThickness(1.0);
      place(well, 0.0, 0.0);
   }

   void addPlayedFill(void)
   {
      m_playedFill = makeRect(0.0, trackHeight(), m_theme.playedFill);
      place(m_playedFill, k_inset, k_rulerHeight + 1.0);
   }

   double trackHeight(void) const
   {
      return (std::max)(0.0, canvasHeight() - (k_rulerHeight + 1.0));
   }

   void addRuler(void)
   {
      if (!hasFrames())
         return;

      const long long total = static_cast<long long>(frameCount());
      const long long major = (std::max)(1LL, static_cast<long long>(chooseLabelStep()));

      addMajorTicks(total, major);
      addMinorTicks(total, major);
   }

   double chooseLabelStep(void) const
   {
      const double framesPerLabel = (k_minLabelPx / usableWidth()) * frameCount();
      return niceFrameStep(framesPerLabel);
   }

   void addMajorTicks(long long total, long long step)
   {
      for (long long frame = 0; frame <= total; frame += step)
         addMajorTick(frame);
   }

   void addMajorTick(long long frame)
   {
      const double x = frameX(static_cast<double>(frame));

      addGridline(x);
      addStem(x, 5.0, m_theme.tickMajor);
      addLabel(x, frame);
   }

   // Minor ticks subdivide the labeled step, skipping the frames a major already
   // marks; suppressed entirely when they would crowd below a few pixels apart.
   void addMinorTicks(long long total, long long major)
   {
      const long long minor {minorStep(major)};
      if (minor <= 0)
         return;

      for (long long frame = 0; frame <= total; frame += minor)
         if (frame % major != 0)
            addStem(frameX(static_cast<double>(frame)), 9.0, m_theme.tick);
   }

   long long minorStep(long long major) const
   {
      const long long candidate = (major % 5 == 0) ? major / 5
                                : (major % 2 == 0) ? major / 2
                                                   : 0;
      const bool roomy = candidate > 0 &&
                         (static_cast<double>(candidate) / frameCount()) * usableWidth() >= 5.0;
      return roomy ? candidate : 0;
   }

   void addGridline(double x)
   {
      const XamlRect line {makeRect(1.0, trackHeight(), m_theme.gridline)};
      place(line, x, k_rulerHeight + 1.0);
   }

   void addStem(double x, double top, const Color& color)
   {
      const XamlRect stem {makeRect(1.0, k_rulerHeight - top, color)};
      place(stem, x, top);
   }

   // Frame number to the right of its tick; the end frame would spill off the right
   // edge, so it is pinned just inside instead of dropped — the clip's full frame
   // span (0 .. total) stays readable now that the textual readout is gone.
   void addLabel(double x, long long frame)
   {
      const std::wstring text {std::to_wstring(frame)};
      const double estWidth {static_cast<double>(text.size()) * k_labelCharPx};

      double left {x + 2.0};
      if (left + estWidth > canvasWidth())
         left = (std::max)(0.0, canvasWidth() - estWidth - 1.0);

      place(makeText(text, 9.0, m_theme.label), left, -1.0);
   }

   // ── Dynamic elements (their extent is set in applyPosition) ──────────────────

   void addPlayhead(void)
   {
      m_playhead = makeRect(k_playheadWidth, canvasHeight(), m_theme.playhead);
      place(m_playhead, k_inset, 0.0);
   }

   void addFlag(void)
   {
      m_flagText = makeText(L"0", 9.0, m_theme.flagText);
      m_flagText.HorizontalAlignment(HorizontalAlignment::Center);
      m_flagText.VerticalAlignment(VerticalAlignment::Center);

      m_flag = makeFlagBorder(m_flagText);
      place(m_flag, k_inset, 0.0);
   }

   Border makeFlagBorder(const TextBlock& content) const
   {
      Border border;
      border.Width(k_flagWidth);
      border.Height(k_flagHeight);
      border.CornerRadius(CornerRadius {3.0, 3.0, 3.0, 3.0});
      border.Background(brush(m_theme.flagFill));
      border.BorderBrush(brush(m_theme.flagBorder));
      border.BorderThickness(Thickness {1.0, 1.0, 1.0, 1.0});
      border.Child(content);
      return border;
   }

   // Move the elapsed fill, playhead and frame flag to the current position; hide
   // them when there is no clip to scrub.
   void applyPosition(void)
   {
      if (!m_playhead || !m_playedFill || !m_flag)
         return;

      setDynamicVisibility(hasFrames() ? Visibility::Visible : Visibility::Collapsed);
      if (!hasFrames())
         return;

      const double x = positionX(m_position);
      m_playedFill.Width((std::max)(0.0, x - k_inset));
      Canvas::SetLeft(m_playhead, x - k_playheadWidth * 0.5);
      placeFlag(x);
   }

   void setDynamicVisibility(Visibility visibility)
   {
      m_playhead.Visibility(visibility);
      m_playedFill.Visibility(visibility);
      m_flag.Visibility(visibility);
   }

   void placeFlag(double x)
   {
      const long long frame = std::llround(m_position * frameCount());
      m_flagText.Text(winrt::hstring {std::to_wstring(frame)});

      const double left = std::clamp(x - k_flagWidth * 0.5, 0.0, (std::max)(0.0, canvasWidth() - k_flagWidth));
      Canvas::SetLeft(m_flag, left);
   }

   // ── Element factories ────────────────────────────────────────────────────────

   XamlRect makeRect(double width, double height, const Color& fill) const
   {
      XamlRect rectangle;
      rectangle.Width(width);
      rectangle.Height(height);
      rectangle.Fill(brush(fill));
      return rectangle;
   }

   TextBlock makeText(const std::wstring& text, double size, const Color& color) const
   {
      TextBlock block;
      block.Text(winrt::hstring {text});
      block.FontSize(size);
      block.FontFamily(FontFamily {L"Consolas"});
      block.Foreground(brush(color));
      return block;
   }

   SolidColorBrush brush(const Color& color) const
   {
      return SolidColorBrush {color};
   }

   void place(const UIElement& element, double left, double top)
   {
      Canvas::SetLeft(element, left);
      Canvas::SetTop(element, top);
      m_canvas.Children().Append(element);
   }

   // ── Pointer scrubbing ─────────────────────────────────────────────────────────

   void onPointerPressed(const IInspectable&, const PointerRoutedEventArgs& args)
   {
      if (m_scrubbing || !hasFrames())   // ignore a second concurrent pointer mid-drag
         return;

      m_scrubbing = true;
      m_canvas.CapturePointer(args.Pointer());
      notifyScrub(true);
      seekToPointer(args);
   }

   void onPointerMoved(const IInspectable&, const PointerRoutedEventArgs& args)
   {
      if (m_scrubbing)
         seekToPointer(args);
   }

   void onPointerReleased(const IInspectable&, const PointerRoutedEventArgs& args)
   {
      if (m_scrubbing)
         m_canvas.ReleasePointerCapture(args.Pointer());

      endScrub();
   }

   // Capture-lost and cancellation both end a drag without a release of their own.
   void onPointerEnd(const IInspectable&, const PointerRoutedEventArgs&)
   {
      endScrub();
   }

   void endScrub(void)
   {
      if (!m_scrubbing)
         return;

      m_scrubbing = false;
      notifyScrub(false);
   }

   void seekToPointer(const PointerRoutedEventArgs& args)
   {
      const double x = args.GetCurrentPoint(m_canvas).Position().X;
      const double normalized = clamp01((x - k_inset) / usableWidth());

      if (m_onSeek)
         m_onSeek(normalized);
   }

   void notifyScrub(bool active)
   {
      if (m_onScrub)
         m_onScrub(active);
   }

   void onSizeChanged(const IInspectable&, const SizeChangedEventArgs&)
   {
      rebuild();
   }
};

// -----------------------------------------------------------------------------
// OTimelineView Implementation
// -----------------------------------------------------------------------------
OTimelineView::OTimelineView() :
   m_pImpl {std::make_unique<Impl>(std::wstring {})}
{}
// -----------------------------------------------------------------------------
OTimelineView::OTimelineView(const std::wstring& objectName) :
   m_pImpl {std::make_unique<Impl>(objectName)}
{}
// -----------------------------------------------------------------------------
OTimelineView::~OTimelineView() noexcept = default;
// -----------------------------------------------------------------------------
const std::wstring& OTimelineView::getName(void) const
{
   return m_pImpl->m_identity.name();
}
// -----------------------------------------------------------------------------
void OTimelineView::setName(const std::wstring& name)
{
   m_pImpl->m_identity.setName(name);
}
// -----------------------------------------------------------------------------
std::uint64_t OTimelineView::getId(void) const
{
   return m_pImpl->m_identity.id();
}
// -----------------------------------------------------------------------------
void OTimelineView::attach(const Canvas& host)
{
   m_pImpl->attach(host);
}
// -----------------------------------------------------------------------------
void OTimelineView::setTheme(const TimelineTheme& theme)
{
   m_pImpl->m_theme = theme;
   m_pImpl->rebuild();
}
// -----------------------------------------------------------------------------
void OTimelineView::setRange(const TimelineRange& range)
{
   m_pImpl->m_range = range;
   m_pImpl->rebuild();
}
// -----------------------------------------------------------------------------
void OTimelineView::setPosition(double normalizedPosition)
{
   m_pImpl->m_position = clamp01(normalizedPosition);
   m_pImpl->applyPosition();
}
// -----------------------------------------------------------------------------
void OTimelineView::onSeek(SeekObserver observer)
{
   m_pImpl->m_onSeek = std::move(observer);
}
// -----------------------------------------------------------------------------
void OTimelineView::onScrubStateChanged(ScrubStateObserver observer)
{
   m_pImpl->m_onScrub = std::move(observer);
}
// -----------------------------------------------------------------------------
