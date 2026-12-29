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

#ifndef AYZIT_TESTS_FAKE_DISPATCHER_TIMER_HPP
#define AYZIT_TESTS_FAKE_DISPATCHER_TIMER_HPP

#include <chrono>
#include <cstddef>
#include <functional>
#include <memory>

namespace winrt::Microsoft::UI::Xaml
{
   // Test double (Fake) of the WinUI DispatcherTimer. The real one needs a UI thread; this
   // one ticks only when a test asks for it, so the tests never depend on the wall clock.
   //
   // The real type behaves like a COM pointer: copies refer to the SAME timer and it can be
   // constructed empty from nullptr. The shared state therefore lives in a shared_ptr.
   class DispatcherTimer
   {
      public:
         using Inspectable = winrt::Windows::Foundation::IInspectable;

         DispatcherTimer() :
            m_state {std::make_shared<State>()}
         {
            latest() = m_state;
         }

         DispatcherTimer(std::nullptr_t) noexcept {}

         explicit operator bool() const noexcept { return m_state != nullptr; }

         void Interval(std::chrono::milliseconds interval) { m_state->interval = interval; }

         // Production writes Tick({this, &Impl::onTick}); this signature accepts that spelling.
         struct Handler
         {
            template <typename Object, typename Method>
            Handler(Object* object, Method method) :
               m_call {[object, method] { (object->*method)(Inspectable {nullptr}, Inspectable {nullptr}); }}
            {}

            std::function<void()> m_call;
         };

         void Tick(const Handler& handler) { m_state->onTick = handler.m_call; }

         void Start() { m_state->enabled = true;  ++m_state->startCount; }
         void Stop()  { m_state->enabled = false; ++m_state->stopCount; }

         bool IsEnabled() const { return m_state->enabled; }

         //
         // The test's side: watch the most recently built timer and tick it by hand
         //

         struct State
         {
            std::chrono::milliseconds interval {0};
            std::function<void()>     onTick;
            bool                      enabled {false};
            int                       startCount {0};
            int                       stopCount {0};
         };

         static std::shared_ptr<State> latestState() { return latest().lock(); }

      private:
         // weak_ptr: once the controller is destroyed the test never holds a dangling pointer.
         static std::weak_ptr<State>& latest()
         {
            static std::weak_ptr<State> s_latest;
            return s_latest;
         }

         std::shared_ptr<State> m_state;
   };
}

#endif // !AYZIT_TESTS_FAKE_DISPATCHER_TIMER_HPP
