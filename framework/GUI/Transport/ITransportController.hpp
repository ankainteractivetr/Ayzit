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

#ifndef ANKA_GUI_TRANSPORT_ITRANSPORTCONTROLLER_HPP
#define ANKA_GUI_TRANSPORT_ITRANSPORTCONTROLLER_HPP

#include "framework/Core/Object/IObject.hpp"
#include "PlaybackStatus.hpp"

#include <chrono>
#include <functional>

namespace anka::GUI::Transport
{
   /*
   * Abstract Transport Controller Interface
   *
   * A media-player playhead over a single, fixed-length timeline. It owns only
   * a normalized position in [0,1], a play state and a speed multiplier — it
   * knows nothing about what is being played (a 3D animation clip, a GIF, an
   * audio track), so it is reusable across programs. Observers learn of every
   * advance and state change through dependency-injected std::functions, so a
   * view stays decoupled from the concrete clock behind this interface.
   *
   */
   class ITransportController : public anka::Core::Object::IObject
   {
      public:

         // Position advances each tick; reported normalized to the duration.
         using PositionObserver = std::function<void(double normalizedPosition)>;
         using StatusObserver   = std::function<void(PlaybackStatus status)>;

         virtual ~ITransportController() noexcept override = default;

         // The length of the timeline being scrubbed. Speed scales how fast the
         // playhead crosses it; a zero/negative duration is ignored.
         virtual void setDuration(std::chrono::milliseconds duration) = 0;

         // Playback rate as a multiple of real time (1.0 == real time). Values
         // at or below zero are ignored, so the playhead never stalls or reverses.
         virtual void setSpeed(double multiplier) = 0;
         virtual double speed(void) const = 0;

         // How fast the playhead moves at this moment, as a signed multiple of real time:
         // 0 while it is held (stopped, paused or suspended), negative during a rewind,
         // otherwise the speed or the shuttle rate. Together with position() it lets a
         // renderer on another thread work out the playhead between two reads.
         virtual double rate(void) const = 0;

         // Start / hold / stop. play() resumes from the current position;
         // stop() pauses and rewinds to the start; toggle() flips play/pause.
         virtual void play(void) = 0;
         virtual void pause(void) = 0;
         virtual void togglePlayPause(void) = 0;
         virtual void stop(void) = 0;

         // Freeze / thaw the clock *without* touching the play status, so a host
         // whose window goes to the background doesn't run the timeline on while
         // it is hidden. suspend() halts the playhead's advance; resume() picks it
         // back up from where it froze (only if it was actually playing/shuttling)
         // and credits no time for the gap. Both are idempotent — a second
         // suspend() / resume() before its pair is a no-op — so they pair safely
         // with focus-lost / focus-gained events.
         virtual void suspend(void) = 0;
         virtual void resume(void) = 0;

         // Hold-to-shuttle (jog): temporarily drive the playhead at a *signed* rate
         // that overrides the base speed — positive fast-forwards, negative rewinds
         // (the playhead wraps at either end, so a shuttle never stalls). The public
         // play status is left untouched, so the jog doesn't disturb the Play/Pause
         // state; endShuttle() leaves the playhead wherever the shuttle carried it
         // (no rewind), resuming real-time play only if it was already running. A
         // pair: every beginShuttle() is matched by one endShuttle(), and
         // endShuttle() while not shuttling is a harmless no-op.
         virtual void beginShuttle(double signedRate) = 0;
         virtual void endShuttle(void) = 0;

         // Jump the playhead. seek() takes an absolute normalized position and
         // seekBy() a signed delta; both clamp into [0,1].
         virtual void seek(double normalizedPosition) = 0;
         virtual void seekBy(double normalizedDelta) = 0;


         // Where the playhead stands right now -- exact between two notifications too.
         virtual double position(void) const = 0;
         virtual PlaybackStatus status(void) const = 0;

         // Register the sole observer of each kind (Observer pattern). Passing an
         // empty function detaches. Called on the thread that drives the clock.
         virtual void onPositionChanged(PositionObserver observer) = 0;
         virtual void onStatusChanged(StatusObserver observer) = 0;
   };
}

#endif // ANKA_GUI_TRANSPORT_ITRANSPORTCONTROLLER_HPP
