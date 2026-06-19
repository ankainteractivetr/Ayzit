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

#ifndef ANKA_GRAPHICS_MODEL_MODELNODE_HPP
#define ANKA_GRAPHICS_MODEL_MODELNODE_HPP

#include <DirectXMath.h>

#include <cstdint>
#include <string>
#include <vector>

namespace anka::Graphics::Model
{
   // One node of the scene graph, flattened into Model::nodes: it carries its
   // transform relative to its parent (NOT pre-multiplied — a consumer walks the
   // tree to accumulate world space), the meshes drawn at it, and its children.
   // Storing the hierarchy verbatim (rather than baking transforms into vertices)
   // is what keeps skeletal animation possible later. Links are indices into
   // Model::nodes / Model::meshes; the root is node 0 with parent k_noParent.
   //
   // localTransform is stored row-vector / row-major (the DirectXMath convention,
   // transposed from Assimp's column-vector matrix at load), so a consumer loads
   // it straight into an XMMATRIX and composes a child onto its parent with
   // XMMatrixMultiply(childLocal, parentWorld). Defaults to identity (DirectXMath
   // storage does not initialize itself).
   struct ModelNode
   {
      static constexpr int k_noParent {-1};

      std::wstring      name;
      DirectX::XMFLOAT4X4 localTransform {
         1.0f, 0.0f, 0.0f, 0.0f,
         0.0f, 1.0f, 0.0f, 0.0f,
         0.0f, 0.0f, 1.0f, 0.0f,
         0.0f, 0.0f, 0.0f, 1.0f};

      std::vector<std::uint32_t> meshes;
      std::vector<std::uint32_t> children;

      int parent {k_noParent};
   };
}

#endif // ANKA_GRAPHICS_MODEL_MODELNODE_HPP
