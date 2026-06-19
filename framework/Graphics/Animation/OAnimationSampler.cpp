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
#include "OAnimationSampler.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

using namespace anka::Graphics::Animation;
using namespace DirectX;

using anka::Graphics::Model::AnimationChannel;
using anka::Graphics::Model::ModelAnimationClip;
using anka::Graphics::Model::ModelBone;
using anka::Graphics::Model::QuaternionKey;
using anka::Graphics::Model::VectorKey;


namespace
{
   // The index of the key starting the segment that 'time' falls in: the last key
   // whose time is at or before it (clamped to the final key once time runs past
   // the end). Keys are sorted, so a forward scan is enough for a viewer's clips.
   template <typename Key>
   std::size_t segmentStart(const std::vector<Key>& keys, double time)
   {
      for (std::size_t i = 0; i + 1 < keys.size(); ++i)
         if (time < keys[i + 1].time)
            return i;

      return keys.size() - 1;
   }

   // How far 'time' sits between two key times, in [0,1]; 0 for a zero-length span
   // so coincident keys never divide by zero.
   float blend(double from, double to, double time)
   {
      const double span = to - from;
      return span > 0.0 ? static_cast<float>(std::clamp((time - from) / span, 0.0, 1.0)) : 0.0f;
   }

   XMVECTOR sampleVector(const std::vector<VectorKey>& keys, double time)
   {
      if (keys.size() == 1)
         return XMLoadFloat3(&keys[0].value);

      const std::size_t i = segmentStart(keys, time);
      const std::size_t j = (std::min)(i + 1, keys.size() - 1);
      return XMVectorLerp(XMLoadFloat3(&keys[i].value), XMLoadFloat3(&keys[j].value), blend(keys[i].time, keys[j].time, time));
   }

   XMVECTOR sampleQuaternion(const std::vector<QuaternionKey>& keys, double time)
   {
      if (keys.size() == 1)
         return XMLoadFloat4(&keys[0].value);

      const std::size_t i = segmentStart(keys, time);
      const std::size_t j = (std::min)(i + 1, keys.size() - 1);
      return XMQuaternionSlerp(XMLoadFloat4(&keys[i].value), XMLoadFloat4(&keys[j].value), blend(keys[i].time, keys[j].time, time));
   }

   // The node's bind-pose TRS, pulled out of its rest localTransform. A track the
   // clip never keys falls back to its bind component, not the neutral value —
   // exporters routinely bake rotation-only joint channels and leave the bone's
   // offset translation in the bind pose, so defaulting a missing translation to
   // zero would collapse the limb onto the skeleton root and shred the mesh.
   struct BindPose
   {
      XMVECTOR translation;
      XMVECTOR rotation;
      XMVECTOR scale;
   };

   BindPose decomposeBind(const XMFLOAT4X4& localTransform)
   {
      BindPose bind {};
      if (!XMMatrixDecompose(&bind.scale, &bind.rotation, &bind.translation, XMLoadFloat4x4(&localTransform))) {
         bind.scale       = XMVectorSplatOne();
         bind.rotation    = XMQuaternionIdentity();
         bind.translation = XMVectorZero();
      }
      return bind;
   }

   XMVECTOR trackTranslation(const AnimationChannel& channel, const BindPose& bind, double time)
   {
      return channel.positions.empty() ? bind.translation : sampleVector(channel.positions, time);
   }

   XMVECTOR trackRotation(const AnimationChannel& channel, const BindPose& bind, double time)
   {
      return channel.rotations.empty() ? bind.rotation : sampleQuaternion(channel.rotations, time);
   }

   XMVECTOR trackScale(const AnimationChannel& channel, const BindPose& bind, double time)
   {
      return channel.scales.empty() ? bind.scale : sampleVector(channel.scales, time);
   }

   // The node's animated local transform, row-vector S·R·T (scale, then rotate,
   // then translate — the order a vertex meets them moving outward).
   XMMATRIX localFromChannel(const AnimationChannel& channel, const BindPose& bind, double time)
   {
      const XMMATRIX scale       = XMMatrixScalingFromVector(trackScale(channel, bind, time));
      const XMMATRIX rotation    = XMMatrixRotationQuaternion(trackRotation(channel, bind, time));
      const XMMATRIX translation = XMMatrixTranslationFromVector(trackTranslation(channel, bind, time));

      return XMMatrixMultiply(XMMatrixMultiply(scale, rotation), translation);
   }

   const ModelAnimationClip* resolveClip(const Skeleton& skeleton, int clipIndex)
   {
      if (clipIndex < 0 || static_cast<std::size_t>(clipIndex) >= skeleton.animations.size())
         return nullptr;

      const ModelAnimationClip& clip = skeleton.animations[clipIndex];
      return clip.empty() ? nullptr : &clip;
   }

   // Index the clip's channels by the node each drives, so the per-node walk is a
   // direct lookup. Nodes with no channel stay null and keep their bind transform.
   std::vector<const AnimationChannel*> channelsByNode(const Skeleton& skeleton, const ModelAnimationClip* clip)
   {
      std::vector<const AnimationChannel*> byNode(skeleton.nodes.size(), nullptr);
      if (clip == nullptr)
         return byNode;

      for (const AnimationChannel& channel : clip->channels)
         if (channel.node >= 0 && static_cast<std::size_t>(channel.node) < byNode.size())
            byNode[channel.node] = &channel;

      return byNode;
   }

   // Loop the playback second onto the clip's own tick timeline, wrapping at the
   // clip length so a held transport keeps the animation cycling.
   double clipTicks(const ModelAnimationClip* clip, double seconds)
   {
      if (clip == nullptr || clip->durationTicks <= 0.0)
         return 0.0;

      const double ticks   = seconds * clip->ticksPerSecond;
      const double wrapped = std::fmod(ticks, clip->durationTicks);
      return wrapped < 0.0 ? wrapped + clip->durationTicks : wrapped;
   }

   XMMATRIX nodeLocal(const Skeleton& skeleton, const std::vector<const AnimationChannel*>& byNode, std::size_t node, double ticks)
   {
      const XMFLOAT4X4& bindLocal = skeleton.nodes[node].localTransform;
      if (byNode[node] == nullptr)
         return XMLoadFloat4x4(&bindLocal);

      // Seed un-keyed tracks from this node's bind TRS so a partial channel keeps
      // its rest offset/rotation/scale instead of snapping to the neutral value.
      return localFromChannel(*byNode[node], decomposeBind(bindLocal), ticks);
   }

   // Accumulate every node's world transform. Nodes are stored parent-before-child
   // (the decoder's traversal order), so a parent's world is always ready when its
   // child reads it — a single forward pass suffices, no recursion.
   void computeNodeGlobals(const Skeleton& skeleton, const std::vector<const AnimationChannel*>& byNode,
                           double ticks, std::vector<XMFLOAT4X4>& globals)
   {
      globals.resize(skeleton.nodes.size());

      for (std::size_t i = 0; i < skeleton.nodes.size(); ++i) {
         const XMMATRIX local  = nodeLocal(skeleton, byNode, i, ticks);
         const int      parent = skeleton.nodes[i].parent;
         const XMMATRIX world  = parent < 0 ? local : XMMatrixMultiply(local, XMLoadFloat4x4(&globals[parent]));
         XMStoreFloat4x4(&globals[i], world);
      }
   }

   // The final skinning matrix, row-vector offset · nodeWorld: a vertex goes mesh
   // space → bone space (offset) → posed WORLD space (nodeWorld, root transform
   // retained). World space matches the rigid meshes, the camera-framed bounds and
   // the world-space light, since skinned draws are placed with gWorld = identity and
   // never re-transformed. An unplaced bone leaves its vertices put.
   XMMATRIX finalBone(const ModelBone& bone, const std::vector<XMFLOAT4X4>& globals)
   {
      if (bone.node < 0 || static_cast<std::size_t>(bone.node) >= globals.size())
         return XMMatrixIdentity();

      const XMMATRIX offset = XMLoadFloat4x4(&bone.offset);
      const XMMATRIX world  = XMLoadFloat4x4(&globals[bone.node]);
      return XMMatrixMultiply(offset, world);
   }

   void computeBonePalette(const Skeleton& skeleton, const std::vector<XMFLOAT4X4>& globals, std::vector<XMFLOAT4X4>& palette)
   {
      palette.resize(skeleton.bones.size());

      for (std::size_t i = 0; i < skeleton.bones.size(); ++i)
         XMStoreFloat4x4(&palette[i], finalBone(skeleton.bones[i], globals));
   }
}


// -----------------------------------------------------------------------------
// OAnimationSampler Implementation
// -----------------------------------------------------------------------------
void OAnimationSampler::pose(const Skeleton& skeleton, int clipIndex, double timeSeconds, SkeletonPose& out) const
{
   const ModelAnimationClip* clip = resolveClip(skeleton, clipIndex);
   const std::vector<const AnimationChannel*> byNode = channelsByNode(skeleton, clip);
   const double ticks = clipTicks(clip, timeSeconds);

   computeNodeGlobals(skeleton, byNode, ticks, out.nodeGlobals);
   computeBonePalette(skeleton, out.nodeGlobals, out.bonePalette);
}
// -----------------------------------------------------------------------------
