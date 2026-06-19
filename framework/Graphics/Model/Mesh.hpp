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

#ifndef ANKA_GRAPHICS_MODEL_MESH_HPP
#define ANKA_GRAPHICS_MODEL_MESH_HPP

#include "BoundingBox.hpp"
#include "Vertex.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace anka::Graphics::Model
{
   // One drawable surface: an indexed triangle list (the importer triangulates,
   // so indices come in threes) over its own vertex array, plus the material it
   // is painted with (index into Model::materials, or k_noMaterial) and its
   // local-space extent. Geometry is mesh-local; a node's transform places it in
   // the scene. A value type — the vertex/index vectors own their storage and the
   // mesh moves cheaply out of the decoder.
   struct Mesh
   {
      static constexpr int k_noMaterial {-1};

      std::wstring name;

      std::vector<Vertex>        vertices;
      std::vector<std::uint32_t> indices;

      int         materialIndex {k_noMaterial};
      BoundingBox bounds;

      std::size_t vertexCount(void) const
      {
         return vertices.size();
      }

      std::size_t triangleCount(void) const
      {
         return indices.size() / 3;
      }
   };
}

#endif // ANKA_GRAPHICS_MODEL_MESH_HPP
