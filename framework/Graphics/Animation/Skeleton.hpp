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

#ifndef ANKA_GRAPHICS_ANIMATION_SKELETON_HPP
#define ANKA_GRAPHICS_ANIMATION_SKELETON_HPP

#include "framework/Graphics/Model/Model.hpp"

#include <DirectXMath.h>

#include <vector>

namespace anka::Graphics::Animation
{
   // The slice of a Model an animator needs to pose it: the node hierarchy, the
   // skeleton, the clips and the root's inverse — but none of the heavy geometry
   // or textures. A renderer lifts one of these out of a Model at upload time and
   // keeps it for the life of the model, so each frame's sampling reads from a
   // few kilobytes of transforms rather than pinning the whole imported scene
   // (which may be hundreds of megabytes of vertices and pixels) in memory.
   //
   // A value type that copies cheaply (the copied vectors hold only transforms and
   // keyframes). hasAnimation() is the "this model can move" test.
   struct Skeleton
   {
      std::vector<Model::ModelNode>          nodes;
      std::vector<Model::ModelBone>          bones;
      std::vector<Model::ModelAnimationClip> animations;

      DirectX::XMFLOAT4X4 globalInverse {
         1.0f, 0.0f, 0.0f, 0.0f,
         0.0f, 1.0f, 0.0f, 0.0f,
         0.0f, 0.0f, 1.0f, 0.0f,
         0.0f, 0.0f, 0.0f, 1.0f};

      bool hasAnimation(void) const
      {
         return !bones.empty() && !animations.empty();
      }
   };

   // Lift the posing data out of a fully decoded model, leaving the original
   // untouched. The geometry and textures stay behind in the Model the caller owns.
   inline Skeleton buildSkeleton(const Model::Model& model)
   {
      Skeleton skeleton;
      skeleton.nodes         = model.nodes;
      skeleton.bones         = model.bones;
      skeleton.animations    = model.animations;
      skeleton.globalInverse = model.globalInverseTransform;

      return skeleton;
   }
}

#endif // ANKA_GRAPHICS_ANIMATION_SKELETON_HPP
