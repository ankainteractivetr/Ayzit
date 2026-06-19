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

#ifndef ANKA_GRAPHICS_COMPOSITOR_OFRAMEMAILBOX_HPP
#define ANKA_GRAPHICS_COMPOSITOR_OFRAMEMAILBOX_HPP

#include <cstdint>
#include <mutex>
#include <optional>

namespace anka::Graphics::Compositor
{
   // What the render worker publishes about a finished scene frame: which ring slot
   // holds it, the fence value that signals its render is complete, the pixel size it
   // was rendered at, and a generation that bumps on resize so the consumer can tell a
   // reshaped frame from a stale one. A plain value type crossing the thread boundary.
   struct FrameTicket
   {
      std::uint32_t slot {0};
      std::uint64_t fenceValue {0};
      std::uint32_t width {0};
      std::uint32_t height {0};
      std::uint64_t generation {0};
   };

   // A thread-safe, latest-wins handoff of one FrameTicket from the producer (the scene
   // render) to the consumer (the compose pass). Both now run on the render worker thread --
   // it produces a frame then immediately claims it to compose -- so claim() takes the frame
   // just published each loop; the latest-wins drop path below is exercised only across a
   // resize reset. The mailbox tracks whether its held ticket was claimed: publish() returns
   // the slot of the previous ticket only when that ticket was never claimed (a genuine drop
   // the producer must free); claim() atomically takes the latest unclaimed ticket and owns
   // its slot until it marks it read. A short critical section guards the single slot. The
   // lock is kept because resize's reset() can still race the worker's publish.
   class OFrameMailbox
   {
      public:

         // Overwrite the held ticket. Returns the previous ticket's slot iff it was never
         // claimed (it is being dropped, so the producer should recycle it); else nullopt.
         std::optional<std::uint32_t> publish(const FrameTicket& ticket);

         // Atomically take the latest ticket if it has not been claimed since publish;
         // false if nothing new (the consumer leaves the last frame on screen). The
         // consumer owns the returned slot until it marks it read.
         bool claim(FrameTicket& out);

         // Forget any held ticket (used on resize, while the worker is parked, so a frame
         // from the old generation is never claimed against the rebuilt ring).
         void reset(void);

      private:

         mutable std::mutex m_mutex;
         FrameTicket        m_ticket;
         bool               m_hasFrame {false};
         bool               m_claimed {false};
   };
}

#endif // ANKA_GRAPHICS_COMPOSITOR_OFRAMEMAILBOX_HPP
