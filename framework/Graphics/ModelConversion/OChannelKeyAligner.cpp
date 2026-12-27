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
#include "OChannelKeyAligner.hpp"

// <windows.h> (via pch) defines min/max macros; Assimp's headers use the real
// std::min / std::max, so neutralize the macros before including them.
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

#include <assimp/anim.h>
#include <assimp/scene.h>

#include <algorithm>
#include <utility>
#include <vector>

using namespace anka::Graphics::ModelConversion;


// Track sampling, file-local so no Assimp type escapes this unit.
namespace
{
   template <typename Key>
   void appendTimes(const Key* keys, unsigned int count, std::vector<double>& times)
   {
      for (unsigned int i = 0; i < count; ++i)
         times.push_back(keys[i].mTime);
   }

   std::vector<double> unionOfKeyTimes(const aiNodeAnim& channel)
   {
      std::vector<double> times;
      appendTimes(channel.mPositionKeys, channel.mNumPositionKeys, times);
      appendTimes(channel.mRotationKeys, channel.mNumRotationKeys, times);
      appendTimes(channel.mScalingKeys,  channel.mNumScalingKeys,  times);

      std::sort(times.begin(), times.end());
      times.erase(std::unique(times.begin(), times.end()), times.end());
      return times;
   }

   template <typename Key>
   bool tracksMatch(const Key* keys, unsigned int count, const std::vector<double>& times)
   {
      if (count != times.size())
         return false;

      for (unsigned int i = 0; i < count; ++i)
         if (keys[i].mTime != times[i])
            return false;

      return true;
   }

   aiVector3D blend(const aiVector3D& a, const aiVector3D& b, float t)
   {
      return a + (b - a) * t;
   }

   aiQuaternion blend(const aiQuaternion& a, const aiQuaternion& b, float t)
   {
      aiQuaternion result;
      aiQuaternion::Interpolate(result, a, b, t);
      return result.Normalize();
   }

   // The track's value at every requested time: held at both ends, interpolated
   // between neighbours, and the node's rest value when the track has no keys.
   template <typename Key, typename Value>
   std::vector<Key> resample(const Key* keys, unsigned int count, const std::vector<double>& times,
                             const Value& rest)
   {
      std::vector<Key> result(times.size());
      unsigned int next {0};

      for (std::size_t i = 0; i < times.size(); ++i) {
         while (next < count && keys[next].mTime <= times[i])
            ++next;

         result[i].mTime = times[i];
         if (count == 0)
            result[i].mValue = rest;
         else if (next == 0)
            result[i].mValue = keys[0].mValue;
         else if (next == count || keys[next - 1].mTime == times[i])
            result[i].mValue = keys[next - 1].mValue;
         else {
            const Key& a {keys[next - 1]};
            const Key& b {keys[next]};
            const auto t = static_cast<float>((times[i] - a.mTime) / (b.mTime - a.mTime));
            result[i].mValue = blend(a.mValue, b.mValue, t);
         }
      }

      return result;
   }
}


// -----------------------------------------------------------------------------
// OChannelKeyAligner::Impl Definition
// -----------------------------------------------------------------------------
struct OChannelKeyAligner::Impl
{
   // The Assimp-owned arrays to put back, and the app-owned replacements. The
   // vectors' heap buffers stay put when m_aligned grows (moves steal them).
   struct Alignment
   {
      aiNodeAnim*              channel {nullptr};
      aiVectorKey*             originalPositions {nullptr};
      aiQuatKey*               originalRotations {nullptr};
      aiVectorKey*             originalScales {nullptr};
      unsigned int             positionCount {0};
      unsigned int             rotationCount {0};
      unsigned int             scaleCount {0};
      std::vector<aiVectorKey> positions;
      std::vector<aiQuatKey>   rotations;
      std::vector<aiVectorKey> scales;
   };

   std::vector<Alignment> m_aligned;

   ~Impl() noexcept
   {
      for (const Alignment& a : m_aligned) {
         a.channel->mPositionKeys    = a.originalPositions;
         a.channel->mRotationKeys    = a.originalRotations;
         a.channel->mScalingKeys     = a.originalScales;
         a.channel->mNumPositionKeys = a.positionCount;
         a.channel->mNumRotationKeys = a.rotationCount;
         a.channel->mNumScalingKeys  = a.scaleCount;
      }
   }

   void install(aiNodeAnim& channel, const aiNode* node, const std::vector<double>& times)
   {
      aiVector3D   restScale {1.0f, 1.0f, 1.0f};
      aiQuaternion restRotation;
      aiVector3D   restPosition;
      if (node)
         node->mTransformation.Decompose(restScale, restRotation, restPosition);

      m_aligned.push_back({&channel, channel.mPositionKeys, channel.mRotationKeys, channel.mScalingKeys,
                           channel.mNumPositionKeys, channel.mNumRotationKeys, channel.mNumScalingKeys,
                           resample(channel.mPositionKeys, channel.mNumPositionKeys, times, restPosition),
                           resample(channel.mRotationKeys, channel.mNumRotationKeys, times, restRotation),
                           resample(channel.mScalingKeys,  channel.mNumScalingKeys,  times, restScale)});

      Alignment& a {m_aligned.back()};
      const auto count = static_cast<unsigned int>(times.size());
      channel.mPositionKeys    = a.positions.data();
      channel.mRotationKeys    = a.rotations.data();
      channel.mScalingKeys     = a.scales.data();
      channel.mNumPositionKeys = count;
      channel.mNumRotationKeys = count;
      channel.mNumScalingKeys  = count;
   }

   void alignChannel(aiNodeAnim& channel, const aiNode* root)
   {
      const std::vector<double> times {unionOfKeyTimes(channel)};

      const bool aligned = tracksMatch(channel.mPositionKeys, channel.mNumPositionKeys, times)
                        && tracksMatch(channel.mRotationKeys, channel.mNumRotationKeys, times)
                        && tracksMatch(channel.mScalingKeys,  channel.mNumScalingKeys,  times);

      if (!aligned && !times.empty())
         install(channel, root ? root->FindNode(channel.mNodeName) : nullptr, times);
   }
};


// -----------------------------------------------------------------------------
// OChannelKeyAligner Implementation
// -----------------------------------------------------------------------------
OChannelKeyAligner::OChannelKeyAligner() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OChannelKeyAligner::~OChannelKeyAligner() noexcept = default;
// -----------------------------------------------------------------------------
void OChannelKeyAligner::alignChannels(aiScene& scene)
{
   for (unsigned int a = 0; a < scene.mNumAnimations; ++a)
      for (unsigned int c = 0; c < scene.mAnimations[a]->mNumChannels; ++c)
         m_pImpl->alignChannel(*scene.mAnimations[a]->mChannels[c], scene.mRootNode);
}
// -----------------------------------------------------------------------------
