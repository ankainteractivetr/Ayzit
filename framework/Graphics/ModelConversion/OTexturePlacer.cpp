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
#include "OTexturePlacer.hpp"

// <windows.h> (via pch) defines min/max macros; Assimp's headers use the real
// std::min / std::max, so neutralize the macros before including them.
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

#include <assimp/material.h>
#include <assimp/scene.h>
#include <assimp/texture.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <unordered_map>
#include <vector>

using namespace anka::Graphics::ModelConversion;

namespace fs = std::filesystem;


// Texture lookup and file writing, file-local so no Assimp type escapes this unit.
namespace
{
   using Bytes = std::vector<char>;

   std::wstring toWide(const char* utf8)
   {
      if (!utf8 || !*utf8)
         return {};

      const int size = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
      std::wstring wide(size > 0 ? size - 1 : 0, L'\0');
      MultiByteToWideChar(CP_UTF8, 0, utf8, -1, wide.data(), size);
      return wide;
   }

   std::string toUtf8(const std::wstring& wide)
   {
      if (wide.empty())
         return {};

      const int size = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), -1, nullptr, 0, nullptr, nullptr);
      std::string utf8(size > 0 ? size - 1 : 0, '\0');
      WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), -1, utf8.data(), size, nullptr, nullptr);
      return utf8;
   }

   // Call visit(reference) for every texture of every material; a non-empty,
   // different return value replaces the reference.
   template <typename Visitor>
   void rewriteReferences(aiScene& scene, Visitor&& visit)
   {
      for (unsigned int m = 0; m < scene.mNumMaterials; ++m) {
         aiMaterial& material {*scene.mMaterials[m]};

         for (unsigned int t = aiTextureType_DIFFUSE; t <= AI_TEXTURE_TYPE_MAX; ++t) {
            const auto type = static_cast<aiTextureType>(t);

            for (unsigned int i = 0; i < material.GetTextureCount(type); ++i) {
               aiString path;
               if (material.GetTexture(type, i, &path) != aiReturn_SUCCESS || path.length == 0)
                  continue;

               const std::string old {path.C_Str()};
               const std::string replacement {visit(old)};
               if (replacement.empty() || replacement == old)
                  continue;

               const aiString updated {replacement};
               material.AddProperty(&updated, AI_MATKEY_TEXTURE(type, i));
            }
         }
      }
   }

   bool isFile(const fs::path& path)
   {
      std::error_code ec;
      return fs::is_regular_file(path, ec);
   }

   // The same places the viewer's decoder looks, so whatever Ayzıt displays it
   // can also convert. Empty when the image is nowhere to be found.
   fs::path findTexture(const fs::path& sourceDir, const fs::path& reference)
   {
      const fs::path candidates[] {
         reference.is_absolute() ? reference : sourceDir / reference,
         sourceDir / reference.filename(),
         sourceDir / L"textures" / reference.filename()
      };

      for (const fs::path& candidate : candidates)
         if (isFile(candidate))
            return candidate;

      return {};
   }

   Bytes readFile(const fs::path& path)
   {
      std::ifstream in {path, std::ios::binary};
      return {std::istreambuf_iterator<char> {in}, std::istreambuf_iterator<char> {}};
   }

   // A raw BGRA texel grid as an uncompressed 32-bit, top-left-origin TGA.
   Bytes encodeTga(const aiTexture& texture)
   {
      Bytes bytes(18, 0);
      bytes[2]  = 2;
      bytes[12] = static_cast<char>(texture.mWidth & 0xFF);
      bytes[13] = static_cast<char>((texture.mWidth >> 8) & 0xFF);
      bytes[14] = static_cast<char>(texture.mHeight & 0xFF);
      bytes[15] = static_cast<char>((texture.mHeight >> 8) & 0xFF);
      bytes[16] = 32;
      bytes[17] = 0x28;

      const auto* texels = reinterpret_cast<const char*>(texture.pcData);
      const std::size_t size = static_cast<std::size_t>(texture.mWidth) * texture.mHeight * sizeof(aiTexel);
      bytes.insert(bytes.end(), texels, texels + size);
      return bytes;
   }

   // mHeight == 0 marks a compressed image file of mWidth bytes.
   Bytes embeddedBytes(const aiTexture& texture)
   {
      if (texture.mHeight != 0)
         return encodeTga(texture);

      const auto* data = reinterpret_cast<const char*>(texture.pcData);
      return {data, data + texture.mWidth};
   }

   // "<image name or fallback>.<real type>": an embedded image may be unnamed, or
   // named without an extension.
   fs::path embeddedFileName(const aiTexture& texture, const std::wstring& fallbackStem)
   {
      const fs::path named {fs::path {toWide(texture.mFilename.C_Str())}.filename()};
      if (texture.mHeight == 0 && named.has_extension())
         return named;

      std::wstring stem {named.stem().wstring()};
      if (stem.empty() || stem.front() == L'*')
         stem = fallbackStem;

      const std::wstring hint {toWide(texture.achFormatHint)};
      const std::wstring extension {texture.mHeight != 0 ? L"tga" : hint.empty() ? L"png" : hint};
      return stem + L"." + extension;
   }

   // A reference that stays inside the output folder is kept, so the source's
   // layout survives; anything else is flattened to its file name.
   fs::path outputReference(const fs::path& reference)
   {
      const fs::path normal {reference.lexically_normal()};
      const bool escapes = normal.has_root_path() || normal.empty() || *normal.begin() == L"..";
      return escapes ? reference.filename() : normal;
   }

   bool writeFile(const fs::path& target, const Bytes& bytes)
   {
      std::error_code ec;
      fs::create_directories(target.parent_path(), ec);

      std::ofstream out {target, std::ios::binary | std::ios::trunc};
      out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
      out.close();
      return out.good();
   }

   // Write 'bytes' under outputDir/reference, stepping to "_2", "_3"... while the
   // name is taken by different content. Returns the reference used, empty on failure.
   fs::path placeBytes(const fs::path& outputDir, const fs::path& reference, const Bytes& bytes)
   {
      fs::path candidate {reference};

      for (int n = 2; isFile(outputDir / candidate); ++n) {
         if (readFile(outputDir / candidate) == bytes)
            return candidate;

         candidate = reference.parent_path()
                   / (reference.stem().wstring() + L"_" + std::to_wstring(n) + reference.extension().wstring());
      }

      return writeFile(outputDir / candidate, bytes) ? candidate : fs::path {};
   }
}


// -----------------------------------------------------------------------------
// OTexturePlacer Implementation
// -----------------------------------------------------------------------------
void OTexturePlacer::repairReferences(aiScene& scene, const std::wstring& sourcePath) const
{
   const fs::path sourceDir {fs::path {sourcePath}.parent_path()};

   rewriteReferences(scene, [&](const std::string& reference) -> std::string {
      if (scene.GetEmbeddedTexture(reference.c_str()))
         return {};

      const fs::path path {toWide(reference.c_str())};
      if (isFile(path.is_absolute() ? path : sourceDir / path))
         return {};

      return toUtf8(findTexture(sourceDir, path).wstring());
   });
}
// -----------------------------------------------------------------------------
void OTexturePlacer::placeBesideOutput(aiScene& scene, const std::wstring& sourcePath,
                                       const std::wstring& outputPath, bool extractEmbedded) const
{
   const fs::path sourceDir {fs::path {sourcePath}.parent_path()};
   const fs::path outputDir {fs::path {outputPath}.parent_path()};

   std::unordered_map<std::string, std::string> placed;   // old reference -> new one

   rewriteReferences(scene, [&](const std::string& reference) -> std::string {
      if (const auto known = placed.find(reference); known != placed.end())
         return known->second;

      fs::path result;
      if (const aiTexture* embedded = scene.GetEmbeddedTexture(reference.c_str())) {
         if (extractEmbedded) {
            // Plain ASCII: not every format's reader copes with other names.
            const std::wstring fallback {L"texture" + std::to_wstring(placed.size())};
            result = placeBytes(outputDir, embeddedFileName(*embedded, fallback), embeddedBytes(*embedded));
         }
      }
      else {
         const fs::path path {toWide(reference.c_str())};
         const fs::path found {findTexture(sourceDir, path)};
         if (!found.empty())
            result = placeBytes(outputDir, outputReference(path), readFile(found));
      }

      return placed[reference] = toUtf8(result.generic_wstring());
   });
}
// -----------------------------------------------------------------------------
