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

#ifndef ANKA_GRAPHICS_ANIMATION_PLAYBACKCUE_HPP
#define ANKA_GRAPHICS_ANIMATION_PLAYBACKCUE_HPP

#include <chrono>

namespace anka::Graphics::Animation
{
   // What to play and how it moves: "clip 'clip' stood at 'seconds' at the instant 'stamp' and
   // runs at 'rate' seconds of animation per real second". The UI thread hands one of these to
   // the render thread, which asks it for the playhead of the frame it is about to draw.
   //
   // A bare time would freeze the pose until the UI thread sends the next one, tying the
   // animation's smoothness to a thread that also does layout and input. With the rate in hand
   // every rendered frame gets its own, exactly timed pose, however irregular the updates are.
   struct PlaybackCue
   {
      using Clock = std::chrono::steady_clock;

      int               clip    {-1};    // index into Model::animations; -1 holds the bind pose
      double            seconds {0.0};
      double            rate    {0.0};   // 0 holds the pose, negative plays backwards
      Clock::time_point stamp   {};

      // The playhead at 'now'. It is not folded into the clip: the sampler loops it, below
      // zero as well. An instant before the stamp counts as the stamp itself.
      double secondsAt(Clock::time_point now) const
      {
         if (rate == 0.0 || now <= stamp)
            return seconds;

         return seconds + std::chrono::duration<double> {now - stamp}.count() * rate;
      }
   };
}

#endif // ANKA_GRAPHICS_ANIMATION_PLAYBACKCUE_HPP
