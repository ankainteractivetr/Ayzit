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
#include "OFrameMailbox.hpp"

using namespace anka::Graphics::Compositor;


// -----------------------------------------------------------------------------
// OFrameMailbox Implementation
// -----------------------------------------------------------------------------
std::optional<std::uint32_t> OFrameMailbox::publish(const FrameTicket& ticket)
{
   const std::lock_guard<std::mutex> lock {m_mutex};

   const bool          droppedUnclaimed = m_hasFrame && !m_claimed;
   const std::uint32_t droppedSlot      = m_ticket.slot;

   m_ticket   = ticket;
   m_hasFrame = true;
   m_claimed  = false;

   return droppedUnclaimed ? std::optional<std::uint32_t> {droppedSlot} : std::nullopt;
}
// -----------------------------------------------------------------------------
bool OFrameMailbox::claim(FrameTicket& out)
{
   const std::lock_guard<std::mutex> lock {m_mutex};

   if (!m_hasFrame || m_claimed)
      return false;

   out       = m_ticket;
   m_claimed = true;
   return true;
}
// -----------------------------------------------------------------------------
void OFrameMailbox::reset(void)
{
   const std::lock_guard<std::mutex> lock {m_mutex};

   m_hasFrame = false;
   m_claimed  = false;
}
// -----------------------------------------------------------------------------
