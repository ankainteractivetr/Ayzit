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
#include "OAnimationRetimer.hpp"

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

using namespace anka::Graphics::ModelConversion;


// Tick arithmetic on one clip, file-local so no Assimp type escapes this unit.
namespace
{
   // Assimp's documented fallback for clips whose source stated no rate — kept
   // identical to the viewer's decoder default so export speed matches playback.
   constexpr double k_defaultTicksPerSecond {25.0};

   double sourceTicksPerSecond(const aiAnimation& animation)
   {
      return animation.mTicksPerSecond > 0.0 ? animation.mTicksPerSecond
                                             : k_defaultTicksPerSecond;
   }

   // Bone/node TRS tracks — the channels every rigged clip carries.
   void rescaleNodeChannel(aiNodeAnim& channel, double toSeconds)
   {
      for (unsigned int key = 0; key < channel.mNumPositionKeys; ++key)
         channel.mPositionKeys[key].mTime *= toSeconds;

      for (unsigned int key = 0; key < channel.mNumRotationKeys; ++key)
         channel.mRotationKeys[key].mTime *= toSeconds;

      for (unsigned int key = 0; key < channel.mNumScalingKeys; ++key)
         channel.mScalingKeys[key].mTime *= toSeconds;
   }

   // Legacy per-mesh keys and morph-target weight keys share the same timeline,
   // so a format that stores them (glTF morphs, for one) stays in sync.
   void rescaleMeshChannel(aiMeshAnim& channel, double toSeconds)
   {
      for (unsigned int key = 0; key < channel.mNumKeys; ++key)
         channel.mKeys[key].mTime *= toSeconds;
   }

   void rescaleMorphChannel(aiMeshMorphAnim& channel, double toSeconds)
   {
      for (unsigned int key = 0; key < channel.mNumKeys; ++key)
         channel.mKeys[key].mTime *= toSeconds;
   }

   // One clip onto the one-tick-per-second timeline: every key time and the
   // duration shrink by the source rate, then the rate itself becomes 1.
   void retimeAnimation(aiAnimation& animation)
   {
      const double toSeconds = 1.0 / sourceTicksPerSecond(animation);

      for (unsigned int i = 0; i < animation.mNumChannels; ++i)
         rescaleNodeChannel(*animation.mChannels[i], toSeconds);

      for (unsigned int i = 0; i < animation.mNumMeshChannels; ++i)
         rescaleMeshChannel(*animation.mMeshChannels[i], toSeconds);

      for (unsigned int i = 0; i < animation.mNumMorphMeshChannels; ++i)
         rescaleMorphChannel(*animation.mMorphMeshChannels[i], toSeconds);

      animation.mDuration      *= toSeconds;
      animation.mTicksPerSecond = 1.0;
   }
}


// -----------------------------------------------------------------------------
// OAnimationRetimer Implementation
// -----------------------------------------------------------------------------
void OAnimationRetimer::retimeToSeconds(aiScene& scene) const
{
   for (unsigned int i = 0; i < scene.mNumAnimations; ++i)
      retimeAnimation(*scene.mAnimations[i]);
}
// -----------------------------------------------------------------------------
