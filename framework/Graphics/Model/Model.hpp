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

#ifndef ANKA_GRAPHICS_MODEL_MODEL_HPP
#define ANKA_GRAPHICS_MODEL_MODEL_HPP

#include "BoundingBox.hpp"
#include "Material.hpp"
#include "Mesh.hpp"
#include "ModelAnimationClip.hpp"
#include "ModelBone.hpp"
#include "ModelNode.hpp"
#include "ModelTexture.hpp"

#include <DirectXMath.h>

#include <cstddef>
#include <string>
#include <vector>

namespace anka::Graphics::Model
{
   // A whole imported scene in system memory, ready to hand to a renderer: the
   // single currency every model decoder produces, just as DecodedImage is for
   // the image layer. It owns its geometry (meshes), look (materials + decoded
   // textures), structure (the node hierarchy), skeleton (bones) and timeline
   // (animation clips), plus the world-space extent for auto-framing and the
   // source format's name for the info panel. A value type — copyable, movable,
   // no manual cleanup — and empty() (no meshes) is the allocation-free "decoding
   // failed" signal.
   //
   // bones is the skeleton Vertex::boneIndices reference; globalInverseTransform
   // is inverse(root node transform), the Assimp / RTR4 constant that would return
   // a posed skeleton to model space. It is carried for that convention but the
   // viewer's skinning leaves it out: the bone palette stays in world space so a
   // skinned draw is placed with gWorld = identity (see OAnimationSampler).
   struct Model
   {
      std::vector<Mesh>               meshes;
      std::vector<Material>           materials;
      std::vector<ModelTexture>       textures;
      std::vector<ModelNode>          nodes;
      std::vector<ModelBone>          bones;
      std::vector<ModelAnimationClip> animations;

      DirectX::XMFLOAT4X4 globalInverseTransform {
         1.0f, 0.0f, 0.0f, 0.0f,
         0.0f, 1.0f, 0.0f, 0.0f,
         0.0f, 0.0f, 1.0f, 0.0f,
         0.0f, 0.0f, 0.0f, 1.0f};

      BoundingBox  bounds;
      std::wstring formatName;   // e.g. L"Wavefront OBJ", from the importer
      std::wstring sourcePath;

      bool empty(void) const
      {
         return meshes.empty();
      }

      bool animated(void) const
      {
         return !bones.empty() && !animations.empty();
      }

      std::size_t totalVertices(void) const;
      std::size_t totalTriangles(void) const;
   };

   inline std::size_t Model::totalVertices(void) const
   {
      std::size_t total {0};

      for (const auto& mesh : meshes)
         total += mesh.vertexCount();

      return total;
   }

   inline std::size_t Model::totalTriangles(void) const
   {
      std::size_t total {0};

      for (const auto& mesh : meshes)
         total += mesh.triangleCount();

      return total;
   }
}

#endif // ANKA_GRAPHICS_MODEL_MODEL_HPP
