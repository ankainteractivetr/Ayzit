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

#ifndef AYZIT_TESTS_ANIMATED_SCENE_HPP
#define AYZIT_TESTS_ANIMATED_SCENE_HPP

#include "support/Assimp.hpp"

#include <vector>

namespace ayzit::Tests
{
   // A hand-made aiScene with one clip that animates one node, for the passes that edit key
   // arrays in place.
   //
   // Ownership is the delicate part: the vendored Assimp DLL is a Release build, so memory may
   // not cross its boundary in a Debug run. Every array lives in this object, and the pointers
   // are cleared before the Assimp destructors run.
   class AnimatedScene final
   {
      public:
         AnimatedScene()
         {
            m_root.mName               = "Node";
            m_channel.mNodeName        = "Node";
            m_animation.mChannels      = &m_channelSlot;
            m_animation.mNumChannels   = 1;
            m_scene.mAnimations        = &m_animationSlot;
            m_scene.mNumAnimations     = 1;
            m_scene.mRootNode          = &m_root;
         }

         ~AnimatedScene() noexcept
         {
            m_channel.mPositionKeys = nullptr;
            m_channel.mRotationKeys = nullptr;
            m_channel.mScalingKeys  = nullptr;
            m_animation.mChannels   = nullptr;
            m_animation.mNumChannels = 0;
            m_scene.mAnimations     = nullptr;
            m_scene.mNumAnimations  = 0;
            m_scene.mRootNode       = nullptr;
         }

         AnimatedScene(const AnimatedScene&) = delete;
         AnimatedScene& operator=(const AnimatedScene&) = delete;

         // Points the channel at the current content of the key vectors.
         aiScene& install(void)
         {
            m_channel.mPositionKeys    = positions.data();
            m_channel.mNumPositionKeys = static_cast<unsigned int>(positions.size());
            m_channel.mRotationKeys    = rotations.data();
            m_channel.mNumRotationKeys = static_cast<unsigned int>(rotations.size());
            m_channel.mScalingKeys     = scales.data();
            m_channel.mNumScalingKeys  = static_cast<unsigned int>(scales.size());
            return m_scene;
         }

         aiAnimation&      animation(void) { return m_animation; }
         const aiNodeAnim& channel(void) const { return m_channel; }
         aiNode&           root(void) { return m_root; }

         std::vector<aiVectorKey> positions;
         std::vector<aiQuatKey>   rotations;
         std::vector<aiVectorKey> scales;

      private:
         aiScene      m_scene;
         aiAnimation  m_animation;
         aiNodeAnim   m_channel;
         aiNode       m_root;
         aiNodeAnim*  m_channelSlot {&m_channel};
         aiAnimation* m_animationSlot {&m_animation};
   };
}

#endif // !AYZIT_TESTS_ANIMATED_SCENE_HPP
