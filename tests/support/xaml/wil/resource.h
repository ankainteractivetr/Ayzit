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

#pragma once

// The two WIL helpers the production dialogs use, re-implemented on top of the fake dispatcher
// queue. The real ones need the Windows App SDK runtime.

#include "../FakeXaml.hpp"

#include <coroutine>
#include <utility>

namespace wil
{
   template <typename Callable>
   class scope_exit_guard final
   {
      public:
         explicit scope_exit_guard(Callable callable) : m_callable {std::move(callable)} {}
         ~scope_exit_guard() noexcept { m_callable(); }

         scope_exit_guard(const scope_exit_guard&) = delete;
         scope_exit_guard& operator=(const scope_exit_guard&) = delete;

      private:
         Callable m_callable;
   };

   template <typename Callable>
   [[nodiscard]] scope_exit_guard<Callable> scope_exit(Callable callable)
   {
      return scope_exit_guard<Callable> {std::move(callable)};
   }

   // Always suspends: the continuation runs when the test turns the queue.
   inline auto resume_foreground(const winrt::Microsoft::UI::Dispatching::DispatcherQueue&)
   {
      struct Awaiter : std::suspend_always
      {
         void await_suspend(std::coroutine_handle<> handle) const { winrt::Microsoft::UI::Dispatching::DispatcherQueue::post(handle); }
      };

      return Awaiter {};
   }
}
