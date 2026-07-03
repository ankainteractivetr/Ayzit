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

#ifndef ANKA_GUI_TRANSPORT_ITIMELINEVIEW_HPP
#define ANKA_GUI_TRANSPORT_ITIMELINEVIEW_HPP

#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.h>

#include <cmath>
#include <functional>

#include "framework/Core/Object/IObject.hpp"

namespace anka::GUI::Transport
{
   // The clip being scrubbed, described in its own terms: how long it runs and how
   // it is sliced into frames. The view turns this into a frame ruler — the
   // "current animation's time details" made visible — so a 25 fps, 50-frame clip
   // shows ticks 0..50, not an opaque 0..1 bar. A totalFrames of zero (a static
   // pose, or no clip) yields an empty ruler.
   struct TimelineRange
   {
      double durationSeconds {0.0};
      double frameRate       {30.0};
      double totalFrames     {0.0};
   };

   // Whether 'rate' reads as a real frame rate. Importers report a clip's TICK
   // rate, which is a frame rate only for formats that have frames — FBX says
   // 24/30/60, but glTF and COLLADA arrive from Assimp at 1000 ticks per second
   // (milliseconds), which would letter a half-second clip as "500 frames".
   inline bool isPlausibleFrameRate(double rate)
   {
      return rate >= 6.0 && rate <= 120.0;
   }

   // A ruler-ready range: a genuine frame rate keeps the clip's true frame
   // count, while tick-based timelines are re-sliced at a film-style rate FOR
   // DISPLAY ONLY — the numbers on the ruler change, playback timing never does.
   inline TimelineRange makeDisplayRange(double durationSeconds, double nativeRate, double nativeFrameCount)
   {
      if (isPlausibleFrameRate(nativeRate))
         return {durationSeconds, nativeRate, nativeFrameCount};

      constexpr double k_displayFrameRate {30.0};
      return {durationSeconds, k_displayFrameRate, std::round(durationSeconds * k_displayFrameRate)};
   }

   // The colors the view paints with, supplied by the host so the timeline wears
   // the surrounding panel's palette instead of hard-coding one. Every field is a
   // plain color; the view builds its own brushes.
   struct TimelineTheme
   {
      winrt::Windows::UI::Color well        {};   // recessed track backdrop
      winrt::Windows::UI::Color wellBorder  {};   // its rim
      winrt::Windows::UI::Color gridline    {};   // faint vertical line at each major frame
      winrt::Windows::UI::Color tick        {};   // minor ruler ticks
      winrt::Windows::UI::Color tickMajor   {};   // labeled major ruler ticks
      winrt::Windows::UI::Color label       {};   // frame-number text
      winrt::Windows::UI::Color playedFill  {};   // elapsed region up to the playhead
      winrt::Windows::UI::Color playhead    {};   // the playhead line
      winrt::Windows::UI::Color flagFill    {};   // the playhead's current-frame tag
      winrt::Windows::UI::Color flagBorder  {};
      winrt::Windows::UI::Color flagText    {};
   };

   /*
   * Abstract Animation-Timeline View Interface
   *
   * An Unreal-Engine-5-style scrub bar over a single clip: a recessed track with a
   * frame ruler, an elapsed fill and a draggable playhead carrying the current
   * frame. It is a pure view — it owns no clock and knows nothing of playback. The
   * host feeds it a normalized position each tick (setPosition) and learns of user
   * scrubbing through dependency-injected observers, so the same widget can front
   * any transport (a 3D animation, a GIF, an audio track) in any program.
   *
   */
   class ITimelineView : public anka::Core::Object::IObject
   {
      public:

         // Fired continuously while the user drags, carrying the scrubbed-to
         // normalized position in [0, 1]; the host seeks its transport to it.
         using SeekObserver = std::function<void(double normalizedPosition)>;

         // Fired true when a drag begins and false when it ends (or is canceled),
         // so the host can pause-while-scrubbing and restore play state after.
         using ScrubStateObserver = std::function<void(bool active)>;

         virtual ~ITimelineView() noexcept override = default;

         // Bind the view to the Canvas it paints onto (AllowDrop / hit-testing are
         // arranged here, so the XAML needs no change). Idempotent: a second call
         // rebinds to the new canvas.
         virtual void attach(const winrt::Microsoft::UI::Xaml::Controls::Canvas& host) = 0;

         // The palette to paint with, and the clip whose frames to rule. setRange
         // rebuilds the static geometry; setPosition only nudges the playhead, so it
         // is cheap enough to call every transport tick.
         virtual void setTheme(const TimelineTheme& theme) = 0;
         virtual void setRange(const TimelineRange& range) = 0;
         virtual void setPosition(double normalizedPosition) = 0;

         virtual void onSeek(SeekObserver observer) = 0;
         virtual void onScrubStateChanged(ScrubStateObserver observer) = 0;
   };
}

#endif // ANKA_GUI_TRANSPORT_ITIMELINEVIEW_HPP
