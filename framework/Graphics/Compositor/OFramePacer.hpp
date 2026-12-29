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

#ifndef ANKA_GRAPHICS_COMPOSITOR_OFRAMEPACER_HPP
#define ANKA_GRAPHICS_COMPOSITOR_OFRAMEPACER_HPP

namespace anka::Graphics::Compositor
{
   // Decides when the next frame is due so that frames come at a steady rate, in the ticks of
   // whatever clock the caller reads (it never asks for the time itself).
   //
   // A caller always notices a due frame a little late, because it was busy drawing. Measuring
   // the next period from that late moment would add every delay to all that follow: with 1.5 ms
   // of drawing, "60 fps" settles at 55. The pacer therefore keeps a fixed SCHEDULE -- a frame's
   // due time follows from the previous due time -- so a delay shortens the next wait instead.
   class OFramePacer final
   {
      public:

         // The distance between two frames. Values below one tick count as one.
         void setPeriod(long long ticks);

         // Whether the next frame is due at 'now'. True until the first frame is reported.
         bool due(long long now) const;

         // A frame went out at 'now': schedule the next. After a gap of more than a whole
         // period the schedule restarts from 'now', so a pause is not caught up in a burst.
         void frameShown(long long now);

      private:

         long long m_period {1};
         long long m_due    {0};
   };
}

#endif // ANKA_GRAPHICS_COMPOSITOR_OFRAMEPACER_HPP
