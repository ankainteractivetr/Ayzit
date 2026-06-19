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

#ifndef ANKA_GRAPHICS_MODEL_MODELANIMATIONCLIP_HPP
#define ANKA_GRAPHICS_MODEL_MODELANIMATIONCLIP_HPP

#include <DirectXMath.h>

#include <chrono>
#include <string>
#include <vector>

namespace anka::Graphics::Model
{
   // One sampled vector value (a position or scale) at a moment on the clip's
   // timeline. 'time' is in the clip's own ticks, not seconds — the sampler scales
   // by ticksPerSecond — and keys arrive sorted, so a lower-bound search finds the
   // bracketing pair to interpolate between.
   struct VectorKey
   {
      double            time {0.0};
      DirectX::XMFLOAT3 value {0.0f, 0.0f, 0.0f};
   };

   // One rotation key: a quaternion (x, y, z, w — the DirectXMath order, ready for
   // XMLoadFloat4) the sampler spherically interpolates, so rotation stays on the
   // unit sphere instead of skewing the way a lerped matrix would.
   struct QuaternionKey
   {
      double            time {0.0};
      DirectX::XMFLOAT4 value {0.0f, 0.0f, 0.0f, 1.0f};
   };

   // Every keyframe the clip animates for one node, the three TRS tracks kept
   // apart because a file may key them at different times. 'node' indexes into
   // Model::nodes; an empty track leaves that component at the node's bind value.
   struct AnimationChannel
   {
      int node {-1};

      std::vector<VectorKey>     positions;
      std::vector<QuaternionKey> rotations;
      std::vector<VectorKey>     scales;
   };

   // One animation a file ships: its name, how long it runs (resolved to wall-
   // clock milliseconds so the transport — which scrubs a fixed length and knows
   // nothing of ticks — drives it directly), and the per-node keyframe channels
   // the animation layer samples to pose the skeleton. durationTicks and
   // ticksPerSecond are kept so the sampler can map a playback second back onto
   // the source timeline; a clip with no channels is a label only (static pose).
   struct ModelAnimationClip
   {
      std::wstring              name;
      std::chrono::milliseconds duration {0};

      double durationTicks  {0.0};
      double ticksPerSecond {25.0};

      std::vector<AnimationChannel> channels;

      bool empty(void) const
      {
         return channels.empty();
      }
   };
}

#endif // ANKA_GRAPHICS_MODEL_MODELANIMATIONCLIP_HPP
