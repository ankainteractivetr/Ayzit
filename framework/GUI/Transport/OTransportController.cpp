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

using anka::Core::Object::ObjectIdentity;
using winrt::Microsoft::UI::Xaml::DispatcherTimer;
using winrt::Windows::Foundation::IInspectable;

using namespace anka::GUI::Transport;

namespace
{
   // ~60 Hz: smooth enough that the timeline and readout never visibly step.
   constexpr int                       k_tickMilliseconds {16};
   constexpr std::chrono::milliseconds k_defaultDuration  {4000};

   // Cap on the slice a single tick may credit. A long stall (window dragged,
   // breakpoint, GC pause) leaves a huge gap between ticks; without this clamp
   // the first tick afterward would lurch the playhead forward by all of it.
   constexpr std::chrono::milliseconds k_maxTickSlice     {100};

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

   double                    m_position {0.0};
   double                    m_speed    {1.0};
   std::chrono::milliseconds m_duration {k_defaultDuration};
   PlaybackStatus            m_status   {PlaybackStatus::Stopped};

   // The clock cursor for the measured-elapsed integrator: each tick credits the real
   // time since this stamp (reset whenever the timer (re)starts), not a flat 16 ms.
   std::chrono::steady_clock::time_point m_lastTick {std::chrono::steady_clock::now()};

   // Hold-to-shuttle state: while engaged, m_shuttleRate (signed) drives the tick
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

   explicit Impl(const std::wstring& objectName) :
      m_identity {objectName}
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
   // shuttle in flight is abandoned, so a fresh clip never inherits a stale jog.
   void stop(void)
   {
      m_shuttling = false;
      m_position = 0.0;
      notifyPosition();
      changeStatus(PlaybackStatus::Stopped);
      syncClock();
   }

   void seek(double normalizedPosition)
   {
      m_position = clamp01(normalizedPosition);
      notifyPosition();
   }

   // Engage the jog: run the clock at the signed rate (the tick reads it through
   // effectiveRate()) WITHOUT touching the public status, so the Play/Pause control
   // stays as the user left it while the playhead shuttles.
   void beginShuttle(double signedRate)
   {
      m_shuttling = true;
      m_shuttleRate = signedRate;
      syncClock();
   }

   // Release the jog: hold the playhead where it landed. If real playback was
   // running the clock keeps going (now at the base speed); otherwise stop it,
   // leaving the shuttled-to position in place — never a rewind.
   void endShuttle(void)
   {
      if (!m_shuttling)
         return;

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
   // suspended; syncClock() resets the clock cursor so the hidden gap isn't credited.
   void resume(void)
   {
      if (!m_suspended)
         return;

      m_suspended = false;
      syncClock();
   }

   // The rate this tick advances by: the signed shuttle rate while held, else the
   // base speed. A shuttle can be negative, so the playhead may run either way.
   double effectiveRate(void) const
   {
      return m_shuttling ? m_shuttleRate : m_speed;
   }

   // Whether the clock should be ticking right now: actively playing or jogging,
   // and not frozen by a backgrounded host. The single source of truth the timer
   // is reconciled against, so play/pause/shuttle and suspend/resume never disagree.
   bool clockShouldRun(void) const
   {
      return !m_suspended && (m_status == PlaybackStatus::Playing || m_shuttling);
   }

   // Reconcile the timer with clockShouldRun() — the ONLY place it is started or
   // stopped. Starting resets the clock cursor so a stopped/suspended gap is never
   // credited; already matching the desired state is a no-op (so no stray restart).
   void syncClock(void)
   {
      const bool run {clockShouldRun()};
      if (run == static_cast<bool>(m_timer.IsEnabled()))
         return;

      if (run) {
         resetClock();
         m_timer.Start();
      } else {
         m_timer.Stop();
      }
   }

   // Reset the clock cursor so the next tick measures from now. Called whenever the
   // timer (re)starts, so the first slice after a play/shuttle isn't a stale catch-up.
   void resetClock(void)
   {
      m_lastTick = std::chrono::steady_clock::now();
   }

   // Real milliseconds since the previous tick, clamped to k_maxTickSlice so a long
   // stall can't lurch the playhead, advancing the clock cursor to now.
   double elapsedTickMs(void)
   {
      const auto now   = std::chrono::steady_clock::now();
      const auto slice = (std::min)(std::chrono::duration_cast<std::chrono::milliseconds>(now - m_lastTick), k_maxTickSlice);
      m_lastTick = now;

      return static_cast<double>(slice.count());
   }

   // One timer tick: advance the playhead by the MEASURED elapsed slice (the UI timer
   // fires irregularly and drops ticks under load, so a flat 16 ms would drift), scaled
   // by the active rate and wrapping at either end so playback loops cleanly.
   void onTick(const IInspectable&, const IInspectable&)
   {
      const double durationMs = (std::max)(1.0, static_cast<double>(m_duration.count()));
      m_position = wrap01(m_position + (elapsedTickMs() * effectiveRate()) / durationMs);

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
         m_onPosition(m_position);
   }
};

// -----------------------------------------------------------------------------
// OTransportController Implementation
// -----------------------------------------------------------------------------
OTransportController::OTransportController() :
   m_pImpl {std::make_unique<Impl>(std::wstring {})}
{}
// -----------------------------------------------------------------------------
OTransportController::OTransportController(const std::wstring& objectName) :
   m_pImpl {std::make_unique<Impl>(objectName)}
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
   if (duration.count() > 0)
      m_pImpl->m_duration = duration;
}
// -----------------------------------------------------------------------------
void OTransportController::setSpeed(double multiplier)
{
   if (multiplier > 0.0)
      m_pImpl->m_speed = multiplier;
}
// -----------------------------------------------------------------------------
double OTransportController::speed(void) const
{
   return m_pImpl->m_speed;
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
   m_pImpl->seek(m_pImpl->m_position + normalizedDelta);
}
// -----------------------------------------------------------------------------
double OTransportController::position(void) const
{
   return m_pImpl->m_position;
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
