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
#include "ORotationKeyRefiner.hpp"

// <windows.h> (via pch) defines min/max macros; Assimp's headers use the real
// std::min / std::max, so neutralize the macros before including them.
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

#include <assimp/anim.h>
#include <assimp/matrix4x4.h>
#include <assimp/quaternion.h>
#include <assimp/scene.h>
#include <assimp/vector3.h>

#include <cmath>
#include <vector>

using namespace anka::Graphics::ModelConversion;


// Euler-step prediction and segment subdivision, file-local so no Assimp type
// escapes this unit.
namespace
{
   // A predicted Euler component step above this is a branch flip, not motion —
   // real clips move a few degrees per key, a flip jumps by ~180-360.
   constexpr double k_maxEulerStepDegrees {90.0};

   // Subdivision floor: a branch cut can never be removed, only confined — some
   // adjacent key pair must always straddle it. A fifth of a millisecond is far
   // below any playback sampling interval, so the wrong-pose window it leaves
   // behind is a sliver no frame will land on in practice.
   constexpr double k_minSegmentSeconds {0.0002};

   // The exact Euler triple (degrees) Assimp's FBX writer will emit for 'q' —
   // same matrix Decompose the exporter calls, so the prediction cannot drift.
   aiVector3D exporterEulerDegrees(const aiQuaternion& q)
   {
      aiMatrix4x4 matrix {q.GetMatrix()};
      aiVector3D scale, rotation, translation;
      matrix.Decompose(scale, rotation, translation);

      constexpr double toDegrees {57.29577951308232};
      return rotation * static_cast<float>(toDegrees);
   }

   double eulerStepDegrees(const aiQuaternion& a, const aiQuaternion& b)
   {
      const aiVector3D ea {exporterEulerDegrees(a)};
      const aiVector3D eb {exporterEulerDegrees(b)};

      return std::max({std::fabs(eb.x - ea.x), std::fabs(eb.y - ea.y), std::fabs(eb.z - ea.z)});
   }

   bool splittable(const aiQuatKey& a, const aiQuatKey& b)
   {
      return eulerStepDegrees(a.mValue, b.mValue) > k_maxEulerStepDegrees
          && (b.mTime - a.mTime) > k_minSegmentSeconds;
   }

   aiQuatKey slerpMid(const aiQuatKey& a, const aiQuatKey& b)
   {
      aiQuatKey mid;
      mid.mTime = 0.5 * (a.mTime + b.mTime);
      aiQuaternion::Interpolate(mid.mValue, a.mValue, b.mValue, 0.5f);
      mid.mValue.Normalize();
      return mid;
   }

   // Emit everything after 'a' up to and including 'b', splitting while the
   // exporter's Euler path between neighbours jumps. The midpoint must strictly
   // advance time, which bounds the recursion even for a corrupt file carrying
   // non-finite or astronomically large key times.
   void appendRefined(const aiQuatKey& a, const aiQuatKey& b, std::vector<aiQuatKey>& out)
   {
      if (splittable(a, b)) {
         const aiQuatKey mid {slerpMid(a, b)};
         if (a.mTime < mid.mTime && mid.mTime < b.mTime) {
            appendRefined(a, mid, out);
            appendRefined(mid, b, out);
            return;
         }
      }

      out.push_back(b);
   }

   std::vector<aiQuatKey> refinedKeys(const aiNodeAnim& channel)
   {
      std::vector<aiQuatKey> keys {channel.mRotationKeys[0]};

      for (unsigned int i = 0; i + 1 < channel.mNumRotationKeys; ++i)
         appendRefined(channel.mRotationKeys[i], channel.mRotationKeys[i + 1], keys);

      return keys;
   }
}


// -----------------------------------------------------------------------------
// ORotationKeyRefiner::Impl Definition
// -----------------------------------------------------------------------------
struct ORotationKeyRefiner::Impl
{
   // One refined channel: the Assimp-owned array to put back, and the app-owned
   // replacement the channel points at meanwhile. The vector's heap buffer stays
   // put when m_refined grows (moves steal it), so the installed pointer holds.
   struct Refinement
   {
      aiNodeAnim*            channel {nullptr};
      aiQuatKey*             originalKeys {nullptr};
      unsigned int           originalCount {0};
      std::vector<aiQuatKey> replacement;
   };

   std::vector<Refinement> m_refined;

   ~Impl() noexcept
   {
      restoreAll();
   }

   // Hand every channel its original Assimp-owned array back, so the scene is
   // freed by the CRT that allocated it — never by ours.
   void restoreAll() noexcept
   {
      for (const Refinement& r : m_refined) {
         r.channel->mRotationKeys    = r.originalKeys;
         r.channel->mNumRotationKeys = r.originalCount;
      }

      m_refined.clear();
   }

   // Park the original array in the ledger and point the channel at the grown
   // app-owned copy for the duration of this refiner's lifetime.
   void install(aiNodeAnim& channel, std::vector<aiQuatKey>&& keys)
   {
      m_refined.push_back({&channel, channel.mRotationKeys, channel.mNumRotationKeys, std::move(keys)});

      Refinement& r {m_refined.back()};
      channel.mRotationKeys    = r.replacement.data();
      channel.mNumRotationKeys = static_cast<unsigned int>(r.replacement.size());
   }

   void refineChannel(aiNodeAnim& channel)
   {
      if (channel.mNumRotationKeys < 2)
         return;

      std::vector<aiQuatKey> keys {refinedKeys(channel)};
      if (keys.size() != channel.mNumRotationKeys)
         install(channel, std::move(keys));
   }
};


// -----------------------------------------------------------------------------
// ORotationKeyRefiner Implementation
// -----------------------------------------------------------------------------
ORotationKeyRefiner::ORotationKeyRefiner() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
ORotationKeyRefiner::~ORotationKeyRefiner() noexcept = default;
// -----------------------------------------------------------------------------
void ORotationKeyRefiner::refineForEulerExport(aiScene& scene)
{
   for (unsigned int a = 0; a < scene.mNumAnimations; ++a)
      for (unsigned int c = 0; c < scene.mAnimations[a]->mNumChannels; ++c)
         m_pImpl->refineChannel(*scene.mAnimations[a]->mChannels[c]);
}
// -----------------------------------------------------------------------------
