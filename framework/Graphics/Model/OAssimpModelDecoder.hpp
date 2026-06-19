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

#ifndef ANKA_GRAPHICS_MODEL_OASSIMPMODELDECODER_HPP
#define ANKA_GRAPHICS_MODEL_OASSIMPMODELDECODER_HPP

#include "IModelDecoder.hpp"

namespace anka::Graphics::Model
{
   // The one model backend: Open Asset Import Library (Assimp). It opens every
   // format the linked Assimp build supports — OBJ, FBX, glTF/GLB, COLLADA, STL,
   // PLY, 3DS, Blender and dozens more — so "support every format Assimp can
   // open" is satisfied by this single strategy, and extensions() reports the
   // exact set at runtime rather than from a hand-maintained list.
   //
   // The import is post-processed for a Direct3D real-time viewer (left-handed
   // axes, triangulated, indexed, with generated normals and a tangent basis) and
   // every referenced texture — external or embedded — is decoded to pixels
   // through the framework image layer. Stateless by design: every Assimp call
   // (and <assimp/...>) lives inside the .cpp, so nothing leaks here.
   class OAssimpModelDecoder final : public IModelDecoder
   {
      public:

         OAssimpModelDecoder() = default;

         ~OAssimpModelDecoder() noexcept override = default;

         bool decode(const std::wstring& path, Model& model) const override;

         std::vector<std::wstring> extensions(void) const override;
   };
}

#endif // ANKA_GRAPHICS_MODEL_OASSIMPMODELDECODER_HPP
