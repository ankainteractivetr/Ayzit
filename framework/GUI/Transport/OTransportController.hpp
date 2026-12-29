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

#ifndef ANKA_GUI_TRANSPORT_OTRANSPORTCONTROLLER_HPP
#define ANKA_GUI_TRANSPORT_OTRANSPORTCONTROLLER_HPP

#include "ITransportController.hpp"

#include <chrono>
#include <functional>
#include <memory>
#include <string>

namespace anka::GUI::Transport
{
   /*
   * Concrete Transport Controller
   *
   * Drives the playhead with a WinUI DispatcherTimer ticking on the UI thread,
   * so observers fire on the thread that owns the controls they update. The
   * timeline loops: a clip that runs off the end wraps back to the start, the
   * natural behavior for previewing an animation. Construct it on the UI
   * thread (the timer binds to that thread's dispatcher).
   *
   * The timer only paces the notifications. The playhead itself follows the
   * injected steady clock, so playback keeps true time however late the ticks
   * arrive and position() is exact whenever it is asked.
   *
   */
   class OTransportController final : public ITransportController
   {
      public:

         OTransportController();
         explicit OTransportController(const std::wstring& objectName);

         // The time source is a dependency like any other (the tests drive it by hand);
         // the constructors above use std::chrono::steady_clock.
         using Clock = std::function<std::chrono::steady_clock::time_point()>;
         OTransportController(const std::wstring& objectName, Clock clock);
         OTransportController(const OTransportController& object) = delete;
         OTransportController(OTransportController&& object) noexcept = delete;

         ~OTransportController() noexcept override;

         OTransportController& operator=(const OTransportController& object) = delete;
         OTransportController& operator=(OTransportController&& object) noexcept = delete;

         //
         // IObject overrides
         //

         const std::wstring& getName(void) const override;
         void                setName(const std::wstring& name) override;

         std::uint64_t getId(void) const override;

         //
         // ITransportController overrides
         //

         void setDuration(std::chrono::milliseconds duration) override;

         void setSpeed(double multiplier) override;
         double speed(void) const override;
         double rate(void) const override;

         void play(void) override;
         void pause(void) override;
         void togglePlayPause(void) override;
         void stop(void) override;

         void suspend(void) override;
         void resume(void) override;

         void beginShuttle(double signedRate) override;
         void endShuttle(void) override;

         void seek(double normalizedPosition) override;
         void seekBy(double normalizedDelta) override;

         double position(void) const override;
         PlaybackStatus status(void) const override;

         void onPositionChanged(PositionObserver observer) override;
         void onStatusChanged(StatusObserver observer) override;


      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GUI_TRANSPORT_OTRANSPORTCONTROLLER_HPP
