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

#ifndef ANKA_GRAPHICS_ANIMATION_OANIMATIONSAMPLER_HPP
#define ANKA_GRAPHICS_ANIMATION_OANIMATIONSAMPLER_HPP

#include "Skeleton.hpp"
#include "SkeletonPose.hpp"

#include <cstdint>

namespace anka::Graphics::Animation
{
   // Poses a skeleton for one frame: the keyframe sampling and forward kinematics
   // that turn a clip plus a playback time into the node-world and bone-palette
   // transforms a renderer uploads. This is the textbook skeletal-animation path
   // (learnopengl "Skeletal Animation", RTR4 §4.4): for each animated node,
   // interpolate its translation / rotation / scale tracks and rebuild a local
   // transform; walk the hierarchy to accumulate world transforms; then, per bone,
   // compose offset · nodeWorld into the final skinning matrix (the palette stays in
   // world space — see finalBone in the .cpp for why globalInverse is not folded in).
   //
   // A pure, stateless algorithm object — no GPU, no device, no identity. It owns
   // no state, so one instance serves every frame; the caller supplies the reused
   // SkeletonPose to write into, keeping steady-state animation allocation-free.
   // Kept off any interface on purpose: there is one way to do linear keyframe
   // skinning, and the renderer is its only caller (no polymorphism to earn).
   class OAnimationSampler
   {
      public:

         OAnimationSampler() = default;
         ~OAnimationSampler() noexcept = default;

         // Pose 'skeleton' for clip 'clipIndex' at 'timeSeconds' into that clip
         // (looped to the clip length), filling 'out'. An out-of-range clip, a
         // clip with no channels, or a skeleton with no bones all resolve to the
         // bind pose — so a static model flows through the same one path.
         void pose(const Skeleton& skeleton, int clipIndex, double timeSeconds, SkeletonPose& out) const;
   };
}

#endif // ANKA_GRAPHICS_ANIMATION_OANIMATIONSAMPLER_HPP
