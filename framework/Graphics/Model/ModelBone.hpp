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

#ifndef ANKA_GRAPHICS_MODEL_MODELBONE_HPP
#define ANKA_GRAPHICS_MODEL_MODELBONE_HPP

#include <DirectXMath.h>

#include <string>

namespace anka::Graphics::Model
{
   // One bone of a skinned model's skeleton, flattened into Model::bones and
   // referenced by Vertex::boneIndices. Two pieces make skinning work (RTR4 §4.4):
   //
   //   * offset — the inverse bind matrix, mapping a vertex from mesh space into
   //     this bone's local space at the rest pose, so that re-applying the bone's
   //     animated world transform deforms the mesh. Row-vector / row-major (the
   //     DirectXMath convention, transposed from Assimp's at load), to match every
   //     other matrix the model carries.
   //   * node — the index into Model::nodes whose animated world transform drives
   //     this bone (k_noNode if the file never placed it). The animation poses the
   //     node tree; each bone then reads its node's world here.
   //
   // The final skinning matrix a renderer uploads per frame is, in row-vector
   // order, offset · nodeWorld — assembled by the animation layer, never stored
   // here (the palette stays in world space; globalInverse is not folded in, so a
   // skinned draw uses gWorld = identity). This is the static description; the pose
   // is transient.
   struct ModelBone
   {
      static constexpr int k_noNode {-1};

      // The real-time skinning path uploads one matrix per bone to a fixed shader
      // palette, so a model is capped here; the decoder drops influences past it.
      // A generous ceiling for a character rig (RTR4 cites ~100 typical).
      static constexpr int k_maxBones {256};

      std::wstring        name;
      int                 node {k_noNode};
      DirectX::XMFLOAT4X4 offset {
         1.0f, 0.0f, 0.0f, 0.0f,
         0.0f, 1.0f, 0.0f, 0.0f,
         0.0f, 0.0f, 1.0f, 0.0f,
         0.0f, 0.0f, 0.0f, 1.0f};
   };
}

#endif // ANKA_GRAPHICS_MODEL_MODELBONE_HPP
