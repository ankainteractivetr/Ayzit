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

#ifndef ANKA_GUI_TRANSPORT_OTIMELINEVIEW_HPP
#define ANKA_GUI_TRANSPORT_OTIMELINEVIEW_HPP

#include "ITimelineView.hpp"

#include <memory>
#include <string>

namespace anka::GUI::Transport
{
   /*
   * Concrete Animation-Timeline View
   *
   * Paints the UE5-style scrub bar with Direct-UI shapes parented to the host
   * Canvas: the ruler's ticks and frame labels are static geometry, rebuilt only
   * when the range or the canvas size changes, while the elapsed fill and the
   * playhead are a handful of long-lived shapes whose extent is nudged each tick —
   * so a 60 Hz position feed never re-lays-out the ruler. Pointer drags on the
   * canvas are turned into seek / scrub-state callbacks. Build and drive it on the
   * UI thread (it touches XAML).
   *
   */
   class OTimelineView final : public ITimelineView
   {
      public:

         OTimelineView();
         explicit OTimelineView(const std::wstring& objectName);
         OTimelineView(const OTimelineView& object) = delete;
         OTimelineView(OTimelineView&& object) noexcept = delete;

         ~OTimelineView() noexcept override;

         OTimelineView& operator=(const OTimelineView& object) = delete;
         OTimelineView& operator=(OTimelineView&& object) noexcept = delete;

         //
         // IObject overrides
         //

         const std::wstring& getName(void) const override;
         void                setName(const std::wstring& name) override;

         std::uint64_t getId(void) const override;

         //
         // ITimelineView overrides
         //

         void attach(const winrt::Microsoft::UI::Xaml::Controls::Canvas& host) override;

         void setTheme(const TimelineTheme& theme) override;
         void setRange(const TimelineRange& range) override;
         void setPosition(double normalizedPosition) override;

         void onSeek(SeekObserver observer) override;
         void onScrubStateChanged(ScrubStateObserver observer) override;


      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GUI_TRANSPORT_OTIMELINEVIEW_HPP
