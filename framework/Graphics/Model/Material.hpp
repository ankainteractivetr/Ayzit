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

#ifndef ANKA_GRAPHICS_MODEL_MATERIAL_HPP
#define ANKA_GRAPHICS_MODEL_MATERIAL_HPP

#include <DirectXMath.h>

#include <array>
#include <cstddef>
#include <string>

namespace anka::Graphics::Model
{
   // The metallic-roughness texture channels worth keeping for a real-time PBR
   // viewer, normalized across formats: a legacy OBJ's diffuse map and a glTF's
   // base-color map both land in BaseColor. Count is the slot total, never a
   // channel — it sizes the per-material texture table.
   enum class TextureSlot : std::size_t
   {
      BaseColor = 0,
      Normal,
      MetallicRoughness,
      Emissive,
      Occlusion,
      Height,   // height / displacement map: drives parallax-occlusion + vertex displacement
      Count
   };

   // A surface description distilled to the metallic-roughness model every modern
   // format maps onto: scalar factors with defaults that render a plain white
   // dielectric when a file gives nothing, plus one decoded texture per slot
   // (index into Model::textures, or k_noTexture). The decoder folds legacy
   // diffuse/specular materials into these factors so the consumer sees one model.
   struct Material
   {
      static constexpr int k_noTexture {-1};

      std::wstring name;

      DirectX::XMFLOAT4 baseColor {1.0f, 1.0f, 1.0f, 1.0f};
      DirectX::XMFLOAT4 emissive  {0.0f, 0.0f, 0.0f, 1.0f};
      float             metallic  {0.0f};
      float             roughness {1.0f};
      float             opacity   {1.0f};
      bool              doubleSided {false};

      std::array<int, static_cast<std::size_t>(TextureSlot::Count)> textures {
         k_noTexture, k_noTexture, k_noTexture, k_noTexture, k_noTexture, k_noTexture};

      int texture(TextureSlot slot) const
      {
         return textures[static_cast<std::size_t>(slot)];
      }

      bool hasTexture(TextureSlot slot) const
      {
         return texture(slot) != k_noTexture;
      }
   };
}

#endif // ANKA_GRAPHICS_MODEL_MATERIAL_HPP
