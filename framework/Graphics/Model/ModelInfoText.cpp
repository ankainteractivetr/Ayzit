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
#include "ModelInfoText.hpp"

#include <format>
#include <set>
#include <string>

namespace anka::Graphics::Model::ModelInfoText
{
   namespace
   {
      const std::wstring k_dash {L"—"};

      // Thousands-grouped decimal, e.g. 1240576 -> L"1,240,576", so big vertex
      // and triangle counts stay readable without depending on a set locale.
      std::wstring group(std::size_t value)
      {
         const std::wstring digits {std::to_wstring(value)};
         std::wstring out;

         for (std::size_t i = 0; i < digits.size(); ++i) {
            if (i != 0 && (digits.size() - i) % 3 == 0)
               out.push_back(L',');
            out.push_back(digits[i]);
         }

         return out;
      }
   }

   std::wstring meshes(const Model& model)
   {
      return group(model.meshes.size());
   }

   std::wstring materials(const Model& model)
   {
      return group(model.materials.size());
   }

   std::wstring textures(const Model& model)
   {
      return group(model.textures.size());
   }

   // Counts DECODED maps: the decoder leaves a slot unset when its map fails to decode
   // (missing external file, unsupported codec), so a referenced-but-failed map reads as
   // zero here -- a missing line means "not decoded", not necessarily "not in the source".
   std::size_t slotTextureCount(const Model& model, TextureSlot slot)
   {
      std::set<int> distinct;   // a texture shared by many materials counts once
      for (const Material& material : model.materials)
         if (material.hasTexture(slot))
            distinct.insert(material.texture(slot));

      return distinct.size();
   }

   std::wstring animations(const Model& model)
   {
      return group(model.animations.size());
   }

   std::wstring bones(const Model& model)
   {
      return group(model.bones.size());
   }

   std::wstring vertices(const Model& model)
   {
      return group(model.totalVertices());
   }

   std::wstring triangles(const Model& model)
   {
      return group(model.totalTriangles());
   }

   std::wstring dimensions(const Model& model)
   {
      if (!model.bounds.valid())
         return k_dash;

      const DirectX::XMFLOAT3 size {model.bounds.size()};
      return std::format(L"{:.2f} × {:.2f} × {:.2f}", size.x, size.y, size.z);
   }

   std::wstring format(const Model& model)
   {
      return model.formatName.empty() ? k_dash : model.formatName;
   }

   std::wstring summary(const Model& model)
   {
      return L"Format: "     + format(model)     + L"\n"
             L"Meshes: "     + meshes(model)     + L"\n"
             L"Triangles: "  + triangles(model)  + L"\n"
             L"Vertices: "   + vertices(model)   + L"\n"
             L"Materials: "  + materials(model)  + L"\n"
             L"Textures: "   + textures(model)   + L"\n"
             L"Bones: "      + bones(model)      + L"\n"
             L"Animations: " + animations(model) + L"\n"
             L"Size: "       + dimensions(model);
   }
}
