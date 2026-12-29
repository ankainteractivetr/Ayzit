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

#include "framework/GUI/Transport/OTransportController.hpp"
#include "support/ObjectContract.hpp"

#include <limits>

using namespace std::chrono_literals;
using anka::GUI::Transport::OTransportController;
using anka::GUI::Transport::PlaybackStatus;
using winrt::Microsoft::UI::Xaml::DispatcherTimer;

namespace
{
   class TransportTest : public testing::Test
   {
      protected:
         void SetUp() override
         {
            m_transport.onPositionChanged([this](double position) { m_positions.push_back(position); });
            m_transport.onStatusChanged([this](PlaybackStatus status) { m_statuses.push_back(status); });
         }

         void pass(std::chrono::steady_clock::duration time) { m_now += time; }

         // 100 ms later the timer fires: time moves only here, so every result is exact.
         void tickAfter100ms(void)
         {
            pass(100ms);
            m_timer->onTick();
         }

         std::chrono::steady_clock::time_point   m_now {1h};
         OTransportController                    m_transport {L"", [this] { return m_now; }};
         std::shared_ptr<DispatcherTimer::State> m_timer {DispatcherTimer::latestState()};
         std::vector<double>                     m_positions;
         std::vector<PlaybackStatus>             m_statuses;
   };

   using Statuses = std::vector<PlaybackStatus>;
}

TEST_F(TransportTest, HonoursTheObjectContract)
{
   EXPECT_EQ(L"", m_transport.getName());
   EXPECT_EQ(L"transport", OTransportController {L"transport"}.getName());
   ayzit::Tests::expectObjectContract(m_transport);
}

TEST_F(TransportTest, StartsStoppedAtTheBeginning)
{
   EXPECT_EQ(PlaybackStatus::Stopped, m_transport.status());
   EXPECT_EQ(0.0, m_transport.position());
   EXPECT_EQ(1.0, m_transport.speed());
   EXPECT_FALSE(m_timer->enabled);
   EXPECT_EQ(16ms, m_timer->interval);
}

// ---------------------------------------------------------------------------------------
// State machine
// ---------------------------------------------------------------------------------------

TEST_F(TransportTest, PlayPauseStopDriveTheClock)
{
   m_transport.play();
   EXPECT_TRUE(m_timer->enabled);
   m_transport.pause();
   EXPECT_FALSE(m_timer->enabled);
   m_transport.play();
   m_transport.stop();
   EXPECT_FALSE(m_timer->enabled);

   EXPECT_EQ((Statuses {PlaybackStatus::Playing, PlaybackStatus::Paused, PlaybackStatus::Playing, PlaybackStatus::Stopped}), m_statuses);
}

TEST_F(TransportTest, RepeatedCommandsAreSilent)
{
   m_transport.play();
   m_transport.play();
   EXPECT_EQ(1, m_timer->startCount);
   m_transport.pause();
   m_transport.pause();
   EXPECT_EQ(2u, m_statuses.size());
}

TEST_F(TransportTest, PauseWhileStoppedDoesNothing)
{
   m_transport.pause();

   EXPECT_EQ(PlaybackStatus::Stopped, m_transport.status());
   EXPECT_TRUE(m_statuses.empty());
}

TEST_F(TransportTest, ToggleFlipsBetweenPlayingAndPaused)
{
   m_transport.togglePlayPause();
   EXPECT_EQ(PlaybackStatus::Playing, m_transport.status());
   m_transport.togglePlayPause();
   EXPECT_EQ(PlaybackStatus::Paused, m_transport.status());
   m_transport.togglePlayPause();
   EXPECT_EQ(PlaybackStatus::Playing, m_transport.status());
}

TEST_F(TransportTest, PauseHoldsThePositionAndStopRewinds)
{
   m_transport.seek(0.6);
   m_transport.play();
   m_transport.pause();
   EXPECT_EQ(0.6, m_transport.position());

   m_transport.stop();
   EXPECT_EQ(0.0, m_transport.position());
   EXPECT_EQ(0.0, m_positions.back());
}

// The host still needs the rewound position although the status does not change.
TEST_F(TransportTest, StopWhileStoppedReportsThePositionOnly)
{
   m_transport.stop();

   EXPECT_EQ(1u, m_positions.size());
   EXPECT_TRUE(m_statuses.empty());
}

// ---------------------------------------------------------------------------------------
// Seeking
// ---------------------------------------------------------------------------------------

TEST_F(TransportTest, SeekClampsAndNotifies)
{
   for (const auto& [target, expected] : std::initializer_list<std::pair<double, double>> {{0.25, 0.25}, {0.0, 0.0}, {1.0, 1.0}, {-3.0, 0.0}, {7.0, 1.0}, {HUGE_VAL, 1.0}, {-HUGE_VAL, 0.0}}) {
      m_transport.seek(target);
      EXPECT_EQ(expected, m_transport.position());
      EXPECT_EQ(expected, m_positions.back());
   }
}

TEST_F(TransportTest, SeekByIsRelativeAndClamps)
{
   m_transport.seek(0.5);
   m_transport.seekBy(0.25);
   EXPECT_DOUBLE_EQ(0.75, m_transport.position());
   m_transport.seekBy(-0.5);
   EXPECT_DOUBLE_EQ(0.25, m_transport.position());
   m_transport.seekBy(-9.0);
   EXPECT_EQ(0.0, m_transport.position());
   m_transport.seekBy(9.0);
   EXPECT_EQ(1.0, m_transport.position());
}

TEST_F(TransportTest, SeekingKeepsTheStatus)
{
   m_transport.play();
   m_transport.seek(0.5);

   EXPECT_EQ(PlaybackStatus::Playing, m_transport.status());
   EXPECT_TRUE(m_timer->enabled);
}

// ---------------------------------------------------------------------------------------
// Advancing
// ---------------------------------------------------------------------------------------

TEST_F(TransportTest, ATickAdvancesByElapsedOverDuration)
{
   m_transport.setDuration(1000ms);
   m_transport.play();
   tickAfter100ms();

   EXPECT_NEAR(0.1, m_transport.position(), 1e-9);
   EXPECT_EQ(m_transport.position(), m_positions.back());
}

TEST_F(TransportTest, TheDefaultLengthIsFourSeconds)
{
   m_transport.play();
   tickAfter100ms();

   EXPECT_NEAR(0.025, m_transport.position(), 1e-9);
}

// The model must run at the file's speed however rarely the UI thread gets to tick.
TEST_F(TransportTest, LateTicksDoNotSlowThePlayback)
{
   m_transport.setDuration(10'000ms);
   m_transport.play();
   for (const auto gap : {1ms, 16ms, 33ms, 450ms, 2'500ms}) {
      pass(gap);
      m_timer->onTick();
   }

   EXPECT_NEAR(0.3, m_transport.position(), 1e-9);
}

// Between two ticks the renderer still needs a fresh pose for every frame.
TEST_F(TransportTest, ThePositionIsExactWithoutAnyTick)
{
   m_transport.setDuration(1000ms);
   m_transport.play();
   for (int frame {1}; frame <= 30; ++frame) {
      pass(std::chrono::microseconds {16'667});
      EXPECT_NEAR(frame * 0.016667, m_transport.position(), 1e-9);
   }

   EXPECT_TRUE(m_positions.empty());   // asking is not an event
}

TEST_F(TransportTest, AnHourOfPlaybackDoesNotDrift)
{
   m_transport.setDuration(1'900ms);
   m_transport.play();
   for (int tick {0}; tick < 225'000; ++tick) {   // one hour of 16 ms ticks
      pass(16ms);
      m_timer->onTick();
   }

   const double loops {3'600'000.0 / 1'900.0};
   EXPECT_NEAR(loops - std::floor(loops), m_transport.position(), 1e-6);
}

TEST_F(TransportTest, ChangingTheSpeedKeepsTheWayAlreadyCovered)
{
   m_transport.setDuration(1000ms);
   m_transport.play();
   pass(200ms);
   m_transport.setSpeed(2.0);
   EXPECT_NEAR(0.2, m_transport.position(), 1e-9);
   pass(100ms);

   EXPECT_NEAR(0.4, m_transport.position(), 1e-9);
}

TEST_F(TransportTest, ChangingTheLengthKeepsThePosition)
{
   m_transport.setDuration(1000ms);
   m_transport.play();
   pass(500ms);
   m_transport.setDuration(2000ms);
   EXPECT_NEAR(0.5, m_transport.position(), 1e-9);
   pass(500ms);

   EXPECT_NEAR(0.75, m_transport.position(), 1e-9);
}

// A pause between two ticks must neither lose the last few milliseconds nor hide them.
TEST_F(TransportTest, PausingKeepsAndReportsTheExactPlace)
{
   m_transport.setDuration(1000ms);
   m_transport.play();
   pass(7ms);
   m_transport.pause();
   pass(5s);

   EXPECT_NEAR(0.007, m_transport.position(), 1e-9);
   ASSERT_FALSE(m_positions.empty());
   EXPECT_EQ(m_transport.position(), m_positions.back());
}

TEST_F(TransportTest, SpeedScalesTheAdvance)
{
   m_transport.setDuration(1000ms);
   m_transport.setSpeed(2.5);
   m_transport.play();
   tickAfter100ms();

   EXPECT_NEAR(0.25, m_transport.position(), 1e-9);
}

TEST_F(TransportTest, PlaybackLoopsAtTheEnd)
{
   m_transport.setDuration(1000ms);
   m_transport.seek(0.95);
   m_transport.play();
   tickAfter100ms();

   EXPECT_NEAR(0.05, m_transport.position(), 1e-9);
   EXPECT_EQ(PlaybackStatus::Playing, m_transport.status());
}

// A slice longer than the whole clip wraps several times and still lands inside [0, 1).
TEST_F(TransportTest, AClipShorterThanOneTickStaysInRange)
{
   m_transport.setDuration(1ms);
   m_transport.setSpeed(1.3);
   m_transport.play();
   tickAfter100ms();

   EXPECT_GE(m_transport.position(), 0.0);
   EXPECT_LT(m_transport.position(), 1.0);
}

TEST_F(TransportTest, InvalidSpeedsAndDurationsAreIgnored)
{
   m_transport.setSpeed(2.0);
   for (const double speed : {0.0, -1.0, HUGE_VAL, -HUGE_VAL, std::nan("")})
      m_transport.setSpeed(speed);
   EXPECT_EQ(2.0, m_transport.speed());

   m_transport.setDuration(500ms);
   m_transport.setDuration(0ms);
   m_transport.setDuration(-5ms);
   m_transport.play();
   tickAfter100ms();
   EXPECT_NEAR(0.4, m_transport.position(), 1e-9);
}

// Dropping the fraction of a millisecond in every 16 ms tick would play about 3 % slow. Ticks
// closer together than 1 ms make the loss total, which is what this test uses.
TEST_F(TransportTest, FractionsOfAMillisecondAreNotLost)
{
   m_transport.setDuration(1000ms);
   m_transport.play();
   for (int i {0}; i < 2'000; ++i) {
      pass(100us);
      m_timer->onTick();
   }

   EXPECT_NEAR(0.2, m_transport.position(), 1e-9);
}

// NaN passes std::clamp, and playing on would never recover from it.
TEST_F(TransportTest, SeekingToNanKeepsAUsablePosition)
{
   m_transport.seek(0.25);
   m_transport.seek(std::nan(""));
   m_transport.seekBy(std::nan(""));

   EXPECT_EQ(0.25, m_transport.position());
}

TEST_F(TransportTest, ImpossibleRatesDoNotMoveThePosition)
{
   m_transport.seek(0.25);
   for (const double rate : {std::nan(""), std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()}) {
      m_transport.beginShuttle(rate);
      tickAfter100ms();
      EXPECT_EQ(0.25, m_transport.position());
   }
}

// ---------------------------------------------------------------------------------------
// Shuttle
// ---------------------------------------------------------------------------------------

TEST_F(TransportTest, ShuttleRunsTheClockWithoutChangingTheStatus)
{
   m_transport.setDuration(1000ms);
   m_transport.beginShuttle(3.0);
   EXPECT_TRUE(m_timer->enabled);
   tickAfter100ms();
   m_transport.endShuttle();

   EXPECT_FALSE(m_timer->enabled);
   EXPECT_NEAR(0.3, m_transport.position(), 1e-9);   // stays where it was carried
   EXPECT_TRUE(m_statuses.empty());
}

TEST_F(TransportTest, ANegativeShuttleRewindsAndWrapsBelowZero)
{
   m_transport.setDuration(1000ms);
   m_transport.beginShuttle(-2.0);
   tickAfter100ms();

   EXPECT_NEAR(0.8, m_transport.position(), 1e-9);
}

TEST_F(TransportTest, ShuttleOverridesTheSpeedOnlyWhileHeld)
{
   m_transport.setDuration(1000ms);
   m_transport.play();
   m_transport.beginShuttle(-1.0);
   m_transport.endShuttle();
   EXPECT_TRUE(m_timer->enabled);   // playback goes on
   tickAfter100ms();

   EXPECT_NEAR(0.1, m_transport.position(), 1e-9);
}

TEST_F(TransportTest, EndingAShuttleThatNeverBeganIsHarmless)
{
   m_transport.play();
   m_transport.endShuttle();

   EXPECT_TRUE(m_timer->enabled);
}

TEST_F(TransportTest, StopAbandonsAShuttle)
{
   m_transport.beginShuttle(4.0);
   m_transport.stop();

   EXPECT_FALSE(m_timer->enabled);
   EXPECT_EQ(0.0, m_transport.position());
}

// ---------------------------------------------------------------------------------------
// Suspend / resume
// ---------------------------------------------------------------------------------------

TEST_F(TransportTest, SuspendFreezesTheClockAndKeepsTheStatus)
{
   m_transport.play();
   m_transport.suspend();
   m_transport.suspend();
   EXPECT_FALSE(m_timer->enabled);
   EXPECT_EQ(PlaybackStatus::Playing, m_transport.status());

   m_transport.resume();
   m_transport.resume();
   EXPECT_TRUE(m_timer->enabled);
   EXPECT_EQ(1u, m_statuses.size());
}

TEST_F(TransportTest, ResumeStartsNothingThatWasNotRunning)
{
   m_transport.suspend();
   m_transport.resume();

   EXPECT_FALSE(m_timer->enabled);
}

TEST_F(TransportTest, PlayWhileSuspendedStartsOnResume)
{
   m_transport.suspend();
   m_transport.play();
   EXPECT_FALSE(m_timer->enabled);
   m_transport.resume();
   EXPECT_TRUE(m_timer->enabled);
}

TEST_F(TransportTest, AStopWhileSuspendedIsRemembered)
{
   m_transport.play();
   m_transport.suspend();
   m_transport.stop();
   m_transport.resume();

   EXPECT_FALSE(m_timer->enabled);
}

TEST_F(TransportTest, TheHiddenGapIsNotCredited)
{
   m_transport.setDuration(1000ms);
   m_transport.play();
   m_transport.suspend();
   pass(120ms);
   m_transport.resume();
   m_timer->onTick();
   EXPECT_EQ(0.0, m_transport.position());
   tickAfter100ms();

   EXPECT_NEAR(0.1, m_transport.position(), 1e-9);
}

// ---------------------------------------------------------------------------------------
// The pace handed to the renderer
// ---------------------------------------------------------------------------------------

TEST_F(TransportTest, TheRateIsZeroWheneverThePlayheadIsHeld)
{
   EXPECT_EQ(0.0, m_transport.rate());
   m_transport.setSpeed(1.5);
   EXPECT_EQ(0.0, m_transport.rate());
   m_transport.play();
   EXPECT_EQ(1.5, m_transport.rate());
   m_transport.suspend();
   EXPECT_EQ(0.0, m_transport.rate());
   m_transport.resume();
   m_transport.pause();
   EXPECT_EQ(0.0, m_transport.rate());
}

TEST_F(TransportTest, TheRateFollowsTheShuttle)
{
   m_transport.play();
   m_transport.beginShuttle(-2.0);
   EXPECT_EQ(-2.0, m_transport.rate());
   m_transport.endShuttle();
   EXPECT_EQ(1.0, m_transport.rate());
   m_transport.beginShuttle(std::numeric_limits<double>::infinity());
   EXPECT_EQ(0.0, m_transport.rate());   // an impossible rate must not reach the renderer
}

// Position and rate together are what the render thread extrapolates from.
TEST_F(TransportTest, PositionAndRatePredictTheNextPosition)
{
   m_transport.setDuration(2'000ms);
   m_transport.setSpeed(0.5);
   m_transport.play();
   pass(300ms);
   const double predicted {m_transport.position() + m_transport.rate() * 0.040 / 2.0};
   pass(40ms);

   EXPECT_NEAR(predicted, m_transport.position(), 1e-9);
}

// The convenience constructors run on the real clock.
TEST(TransportClockTest, FollowsTheSteadyClockByDefault)
{
   OTransportController transport;
   transport.setDuration(60'000ms);
   transport.play();
   const auto   start = std::chrono::steady_clock::now();
   Sleep(30);
   const double position {transport.position()};
   const auto   passed = std::chrono::steady_clock::now() - start;

   EXPECT_GT(position, 0.0);
   EXPECT_LE(position * 60.0, std::chrono::duration<double> {passed}.count() + 0.01);
}

// ---------------------------------------------------------------------------------------
// Observers and lifetime
// ---------------------------------------------------------------------------------------

TEST_F(TransportTest, ObserversAreOptional)
{
   m_transport.onPositionChanged({});
   m_transport.onStatusChanged({});
   m_transport.play();
   m_timer->onTick();
   m_transport.stop();

   EXPECT_TRUE(m_positions.empty());
   EXPECT_TRUE(m_statuses.empty());
}

TEST_F(TransportTest, AnObserverMayCommandTheTransport)
{
   m_transport.onStatusChanged([this](PlaybackStatus status) { if (status == PlaybackStatus::Playing) m_transport.pause(); });
   m_transport.play();

   EXPECT_EQ(PlaybackStatus::Paused, m_transport.status());
   EXPECT_FALSE(m_timer->enabled);
}

// The tick delegate points back into the controller: a live timer would call freed memory.
TEST_F(TransportTest, DestructionStopsTheTimer)
{
   auto       controller = std::make_unique<OTransportController>();
   const auto timer      = DispatcherTimer::latestState();
   controller->play();
   ASSERT_TRUE(timer->enabled);

   controller.reset();
   EXPECT_FALSE(timer->enabled);
}
