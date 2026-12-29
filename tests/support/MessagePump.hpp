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

#ifndef AYZIT_TESTS_MESSAGE_PUMP_HPP
#define AYZIT_TESTS_MESSAGE_PUMP_HPP

#include <chrono>
#include <functional>

namespace ayzit::Tests
{
   // Turns the message loop of this STA thread until 'done' answers true. False on timeout, so
   // a broken completion fails its test instead of hanging the run.
   inline bool pumpUntil(const std::function<bool()>& done, std::chrono::milliseconds timeout = std::chrono::seconds {10})
   {
      const auto deadline = std::chrono::steady_clock::now() + timeout;
      while (!done()) {
         if (std::chrono::steady_clock::now() > deadline)
            return false;

         MsgWaitForMultipleObjects(0, nullptr, FALSE, 5, QS_ALLINPUT);
         for (MSG message {}; PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE);)
            DispatchMessageW(&message);
      }
      return true;
   }

   // Awaits a WinRT operation from an STA thread, where a blocking get() is not allowed.
   template <typename Operation>
   auto await(const Operation& operation)
   {
      pumpUntil([&operation] { return operation.Status() != winrt::Windows::Foundation::AsyncStatus::Started; });
      return operation.GetResults();
   }
}

#endif // !AYZIT_TESTS_MESSAGE_PUMP_HPP
