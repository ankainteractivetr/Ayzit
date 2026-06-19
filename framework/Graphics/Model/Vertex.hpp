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

#ifndef ANKA_GRAPHICS_MODEL_VERTEX_HPP
#define ANKA_GRAPHICS_MODEL_VERTEX_HPP

#include <DirectXMath.h>

namespace anka::Graphics::Model
{
   // One interleaved vertex, the unit a mesh's vertex buffer is an array of —
   // laid out exactly as a renderer would upload it (position, lighting basis,
   // one UV set, one color set, then the skinning attributes). The tangent basis
   // is always present (the importer derives it) so normal mapping needs no second
   // pass; attributes a source file omits arrive zeroed (the default member
   // initializers, since DirectXMath's storage types do not zero themselves). A
   // C++20 aggregate of DirectXMath POD storage: trivially copyable, so a mesh's
   // vertices upload to the GPU with a single memcpy.
   //
   // boneIndices / boneWeights carry the skin: up to four bones (the learnopengl
   // / RTR4 limit) index into Model::bones, weighting how each moves this vertex.
   // An all-zero weight marks an unskinned vertex (a rigid mesh) — the skinning
   // shader passes it through untouched and the node transform places it instead.
   struct Vertex
   {
      static constexpr int k_maxBoneInfluence {4};

      DirectX::XMFLOAT3 position  {0.0f, 0.0f, 0.0f};
      DirectX::XMFLOAT3 normal    {0.0f, 0.0f, 0.0f};
      DirectX::XMFLOAT3 tangent   {0.0f, 0.0f, 0.0f};
      DirectX::XMFLOAT3 bitangent {0.0f, 0.0f, 0.0f};
      DirectX::XMFLOAT2 uv        {0.0f, 0.0f};
      DirectX::XMFLOAT4 color     {1.0f, 1.0f, 1.0f, 1.0f};

      DirectX::XMUINT4  boneIndices {0u, 0u, 0u, 0u};
      DirectX::XMFLOAT4 boneWeights {0.0f, 0.0f, 0.0f, 0.0f};
   };
}

#endif // ANKA_GRAPHICS_MODEL_VERTEX_HPP
