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
#include "OTransportController.hpp"
#include "framework/Core/Object/ObjectIdentity.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <utility>

using anka::Core::Object::ObjectIdentity;
using winrt::Microsoft::UI::Xaml::DispatcherTimer;
using winrt::Windows::Foundation::IInspectable;

using namespace anka::GUI::Transport;

namespace
{
   // ~60 Hz: smooth enough that the timeline and readout never visibly step.
   constexpr int                       k_tickMilliseconds {16};
   constexpr std::chrono::milliseconds k_defaultDuration  {4000};

   double clamp01(double value)
   {
      return std::clamp(value, 0.0, 1.0);
   }

   // Fold a position into [0, 1) so the playhead loops at *both* ends: forward
   // playback wraps past 1 back to 0, a reverse shuttle wraps below 0 up to ~1.
   double wrap01(double value)
   {
      return value - std::floor(value);
   }
}

// -----------------------------------------------------------------------------
// OTransportController::Impl Definition
// -----------------------------------------------------------------------------
struct OTransportController::Impl
{
   ObjectIdentity  m_identity;
   DispatcherTimer m_timer {nullptr};

   // The playhead is kept as an ANCHOR, not as a running sum: "it stood at m_anchorPosition at
   // the instant m_anchorTime". While the clock runs, position() derives the current place
   // from the time that has passed since, so it is exact at any moment -- not only on a tick --
   // and neither a late timer nor a dropped tick can slow the playback down.
   Clock                                 m_now;
   double                                m_anchorPosition {0.0};
   std::chrono::steady_clock::time_point m_anchorTime {};
   bool                                  m_running {false};   // mirrors the timer; see syncClock()

   double                    m_speed    {1.0};
   std::chrono::milliseconds m_duration {k_defaultDuration};
   PlaybackStatus            m_status   {PlaybackStatus::Stopped};

   // Hold-to-shuttle state: while engaged, m_shuttleRate (signed) drives the playhead
   // instead of m_speed. The public play status is left untouched across a shuttle,
   // so the Play/Pause control never flicks while the playhead jogs — endShuttle()
   // simply stops the clock again unless real playback was already running.
   bool   m_shuttling   {false};
   double m_shuttleRate {0.0};

   // Set while the host window is in the background: gates the timer off without
   // touching the play status, so a hidden window doesn't advance the timeline.
   bool m_suspended {false};

   PositionObserver m_onPosition;
   StatusObserver   m_onStatus;

   Impl(const std::wstring& objectName, Clock clock) :
      m_identity {objectName},
      m_now {std::move(clock)}
   {
      m_timer = DispatcherTimer();
      m_timer.Interval(std::chrono::milliseconds {k_tickMilliseconds});
      m_timer.Tick({this, &Impl::onTick});
   }

   // The Tick delegate holds a raw pointer back here, so the timer must never
   // outlive this Impl: stop it before the members it touches are destroyed.
   ~Impl(void)
   {
      if (m_timer)
         m_timer.Stop();
   }

   void play(void)
   {
      if (m_status == PlaybackStatus::Playing)
         return;

      changeStatus(PlaybackStatus::Playing);
      syncClock();
   }

   void pause(void)
   {
      if (m_status != PlaybackStatus::Playing)
         return;

      changeStatus(PlaybackStatus::Paused);
      syncClock();
   }

   void togglePlayPause(void)
   {
      if (m_status == PlaybackStatus::Playing)
         pause();
      else
         play();
   }

   // Park at the start with the clock stopped — the canonical "rewound" rest. Any
   // shuttle in flight is abandoned, so a fresh clip never inherits a stale jog. The
   // rewind comes last: a clock still running would move the playhead off zero again.
   void stop(void)
   {
      m_shuttling = false;
      changeStatus(PlaybackStatus::Stopped);
      syncClock();
      seek(0.0);
   }

   // NaN is no position (and slips through std::clamp), so it leaves the playhead alone.
   void seek(double normalizedPosition)
   {
      if (std::isnan(normalizedPosition))
         return;

      anchorAt(clamp01(normalizedPosition));
      notifyPosition();
   }

   // The clip length and the base speed both feed the running playhead, so the way covered so
   // far is banked at the old value first; the new one counts from this instant on.
   void setDuration(std::chrono::milliseconds duration)
   {
      if (duration.count() <= 0)
         return;

      anchorAt(position());
      m_duration = duration;
   }

   void setSpeed(double multiplier)
   {
      if (!std::isfinite(multiplier) || multiplier <= 0.0)
         return;

      anchorAt(position());
      m_speed = multiplier;
   }

   // Engage the jog: run the clock at the signed rate WITHOUT touching the public status, so
   // the Play/Pause control stays as the user left it while the playhead shuttles. An infinite
   // or NaN rate holds the playhead still instead of wrecking its position for good.
   void beginShuttle(double signedRate)
   {
      anchorAt(position());
      m_shuttling = true;
      m_shuttleRate = std::isfinite(signedRate) ? signedRate : 0.0;
      syncClock();
   }

   // Release the jog: hold the playhead where it landed. If real playback was
   // running the clock keeps going (now at the base speed); otherwise stop it,
   // leaving the shuttled-to position in place — never a rewind.
   void endShuttle(void)
   {
      if (!m_shuttling)
         return;

      anchorAt(position());
      m_shuttling = false;
      m_shuttleRate = 0.0;
      syncClock();
   }

   // Freeze the clock for a backgrounded host: the timer stops but the play status
   // is left as-is, so resume() can tell whether to start ticking again.
   void suspend(void)
   {
      if (m_suspended)
         return;

      m_suspended = true;
      syncClock();
   }

   // Thaw the clock: resume ticking only if playback (or a shuttle) was live when
   // suspended; syncClock() re-anchors the playhead so the hidden gap isn't credited.
   void resume(void)
   {
      if (!m_suspended)
         return;

      m_suspended = false;
      syncClock();
   }

   // The rate the playhead moves at right now: nothing while the clock is held, the signed
   // shuttle rate while jogging (negative runs backwards), else the base speed.
   double rate(void) const
   {
      if (!m_running)
         return 0.0;

      return m_shuttling ? m_shuttleRate : m_speed;
   }

   // Where the playhead stands at this very instant, folded so that playback loops at both
   // ends. A target too large to represent leaves the playhead where it was anchored.
   double position(void) const
   {
      if (!m_running)
         return m_anchorPosition;

      using Milliseconds = std::chrono::duration<double, std::milli>;
      const double elapsedMs = Milliseconds {m_now() - m_anchorTime}.count();
      const double target    = m_anchorPosition + elapsedMs * rate() / static_cast<double>(m_duration.count());

      return std::isfinite(target) ? wrap01(target) : m_anchorPosition;
   }

   // Restart the measurement at 'position', now.
   void anchorAt(double position)
   {
      m_anchorPosition = position;
      m_anchorTime     = m_now();
   }

   // Whether the clock should be ticking right now: actively playing or jogging,
   // and not frozen by a backgrounded host. The single source of truth the timer
   // is reconciled against, so play/pause/shuttle and suspend/resume never disagree.
   bool clockShouldRun(void) const
   {
      return !m_suspended && (m_status == PlaybackStatus::Playing || m_shuttling);
   }

   // Reconcile the timer with clockShouldRun() — the ONLY place it is started or stopped.
   // The playhead is anchored right here in both directions: stopping keeps the exact place it
   // had reached, starting measures from now, so a held or hidden gap is never credited. A
   // stop falls between two ticks, so the observer is told the final place as well.
   void syncClock(void)
   {
      const bool run {clockShouldRun()};
      if (run == m_running)
         return;

      anchorAt(position());
      m_running = run;
      run ? m_timer.Start() : m_timer.Stop();

      if (!run)
         notifyPosition();
   }

   // One timer tick only REPORTS the playhead, it does not move it: the UI timer fires
   // irregularly and drops ticks under load, so nothing may depend on how often it comes.
   void onTick(const IInspectable&, const IInspectable&)
   {
      notifyPosition();
   }

   void changeStatus(PlaybackStatus status)
   {
      if (m_status == status)
         return;

      m_status = status;
      if (m_onStatus)
         m_onStatus(status);
   }

   void notifyPosition(void)
   {
      if (m_onPosition)
         m_onPosition(position());
   }
};

// -----------------------------------------------------------------------------
// OTransportController Implementation
// -----------------------------------------------------------------------------
OTransportController::OTransportController() :
   OTransportController {std::wstring {}}
{}
// -----------------------------------------------------------------------------
OTransportController::OTransportController(const std::wstring& objectName) :
   OTransportController {objectName, &std::chrono::steady_clock::now}
{}
// -----------------------------------------------------------------------------
OTransportController::OTransportController(const std::wstring& objectName, Clock clock) :
   m_pImpl {std::make_unique<Impl>(objectName, std::move(clock))}
{}
// -----------------------------------------------------------------------------
OTransportController::~OTransportController() noexcept = default;
// -----------------------------------------------------------------------------
const std::wstring& OTransportController::getName(void) const
{
   return m_pImpl->m_identity.name();
}
// -----------------------------------------------------------------------------
void OTransportController::setName(const std::wstring& name)
{
   m_pImpl->m_identity.setName(name);
}
// -----------------------------------------------------------------------------
std::uint64_t OTransportController::getId(void) const
{
   return m_pImpl->m_identity.id();
}
// -----------------------------------------------------------------------------
void OTransportController::setDuration(std::chrono::milliseconds duration)
{
   m_pImpl->setDuration(duration);
}
// -----------------------------------------------------------------------------
void OTransportController::setSpeed(double multiplier)
{
   m_pImpl->setSpeed(multiplier);
}
// -----------------------------------------------------------------------------
double OTransportController::speed(void) const
{
   return m_pImpl->m_speed;
}
// -----------------------------------------------------------------------------
double OTransportController::rate(void) const
{
   return m_pImpl->rate();
}
// -----------------------------------------------------------------------------
void OTransportController::play(void)
{
   m_pImpl->play();
}
// -----------------------------------------------------------------------------
void OTransportController::pause(void)
{
   m_pImpl->pause();
}
// -----------------------------------------------------------------------------
void OTransportController::togglePlayPause(void)
{
   m_pImpl->togglePlayPause();
}
// -----------------------------------------------------------------------------
void OTransportController::stop(void)
{
   m_pImpl->stop();
}
// -----------------------------------------------------------------------------
void OTransportController::suspend(void)
{
   m_pImpl->suspend();
}
// -----------------------------------------------------------------------------
void OTransportController::resume(void)
{
   m_pImpl->resume();
}
// -----------------------------------------------------------------------------
void OTransportController::beginShuttle(double signedRate)
{
   m_pImpl->beginShuttle(signedRate);
}
// -----------------------------------------------------------------------------
void OTransportController::endShuttle(void)
{
   m_pImpl->endShuttle();
}
// -----------------------------------------------------------------------------
void OTransportController::seek(double normalizedPosition)
{
   m_pImpl->seek(normalizedPosition);
}
// -----------------------------------------------------------------------------
void OTransportController::seekBy(double normalizedDelta)
{
   m_pImpl->seek(m_pImpl->position() + normalizedDelta);
}
// -----------------------------------------------------------------------------
double OTransportController::position(void) const
{
   return m_pImpl->position();
}
// -----------------------------------------------------------------------------
PlaybackStatus OTransportController::status(void) const
{
   return m_pImpl->m_status;
}
// -----------------------------------------------------------------------------
void OTransportController::onPositionChanged(PositionObserver observer)
{
   m_pImpl->m_onPosition = std::move(observer);
}
// -----------------------------------------------------------------------------
void OTransportController::onStatusChanged(StatusObserver observer)
{
   m_pImpl->m_onStatus = std::move(observer);
}
// -----------------------------------------------------------------------------
