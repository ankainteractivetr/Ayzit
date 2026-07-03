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
#include "OAssimpModelExporter.hpp"
#include "OAnimationRetimer.hpp"
#include "ORotationKeyRefiner.hpp"

// <windows.h> (via pch) defines min/max macros; Assimp's headers use the real
// std::min / std::max, so neutralize the macros before including them.
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

#include <assimp/Exporter.hpp>
#include <assimp/Importer.hpp>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

using namespace anka::Graphics::ModelConversion;


// Assimp plumbing, file-local so it never leaks beyond this translation unit.
namespace
{
   // -------------------------------------------------------------------------
   // String conversion (Assimp speaks UTF-8; the app speaks wide)
   // -------------------------------------------------------------------------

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


   // -------------------------------------------------------------------------
   // Export format description -> WritableModelFormat
   // -------------------------------------------------------------------------

   // "Autodesk FBX (.fbx)" — Assimp's own description plus the extension it writes,
   // so the dropdown reads naturally even for ids the user would not recognize.
   std::wstring friendlyLabel(const aiExportFormatDesc& description)
   {
      const std::wstring text      = toWide(description.description);
      const std::wstring extension = toWide(description.fileExtension);

      return extension.empty() ? text : text + L" (." + extension + L")";
   }

   // The exporters of THIS Assimp build (6.0.5) that really write aiScene
   // animations, verified by exporting a rigged clip and re-importing it (plus
   // source reading for the dump formats, which have no importer). Everything
   // else — .x, .obj, .stl, .3ds, .3mf and glTF *1.x* among them — silently
   // writes a static scene, so the UI warns before animation is thrown away.
   bool formatCarriesAnimations(std::string_view formatId)
   {
      return formatId == "fbx"     || formatId == "fbxa"   || formatId == "glb2"
          || formatId == "gltf2"   || formatId == "collada"
          || formatId == "assbin"  || formatId == "assxml" || formatId == "assjson";
   }

   // Skip entries Assimp leaves without an id (defensive — a format with no id
   // can never be requested), and keep everything else verbatim from the build.
   void appendFormat(const aiExportFormatDesc* description, std::vector<WritableModelFormat>& formats)
   {
      if (!description || !description->id || !*description->id)
         return;

      formats.push_back({toWide(description->id), toWide(description->fileExtension),
                         friendlyLabel(*description), formatCarriesAnimations(description->id)});
   }


   // -------------------------------------------------------------------------
   // Import preset for export
   // -------------------------------------------------------------------------

   // Target formats that carry textures INSIDE the written file. For these,
   // aiProcess_EmbedTextures (applied at import — Assimp skips already-applied
   // idempotent steps when exporting an importer-side scene, so it must run at read
   // time) inlines external images so the exporter can pack them in. For external-
   // reference formats (OBJ / COLLADA / glTF-text) embedding only rewrites texture
   // paths to "*N", which they cannot resolve — so it is NOT applied there; their
   // textures are written beside the output instead (writeSidecarTextures).
   bool formatEmbedsTextures(const std::string& formatId)
   {
      return formatId == "glb2" || formatId == "glb" || formatId == "fbx" || formatId == "fbxa";
   }

   // The re-import is deliberately minimal: triangulate (most exporters require it),
   // and only for an embedding target inline the textures. It must NOT bake the
   // viewer's left-handed / normal / tangent processing into an exported asset.
   unsigned int importFlags(const ModelExportJob& job, bool embeddingTarget)
   {
      unsigned int flags = aiProcess_Triangulate;

      if (job.embedTextures && embeddingTarget)
         flags |= aiProcess_EmbedTextures;

      return flags;
   }

   // -------------------------------------------------------------------------
   // Sidecar textures — for external-reference targets (OBJ / COLLADA / glTF-text),
   // Assimp writes the texture PATH into the material file but never the texture
   // BYTES, so a converted asset reopens untextured. We place each referenced
   // texture beside the output so those paths resolve.
   // -------------------------------------------------------------------------

   bool writeBytes(const std::filesystem::path& target, const void* data, std::size_t size)
   {
      std::ofstream out {target, std::ios::binary | std::ios::trunc};
      out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
      return out.good();
   }

   // The embedded scene texture matching 'name' by file name — the material's
   // reference and the aiTexture's own name can differ by their folder prefix.
   const aiTexture* embeddedByName(const aiScene* scene, const std::wstring& name)
   {
      for (unsigned int i = 0; i < scene->mNumTextures; ++i)
         if (std::filesystem::path {toWide(scene->mTextures[i]->mFilename.C_Str())}.filename() == name)
            return scene->mTextures[i];

      return nullptr;
   }

   // Write the embedded bytes (a compressed blob — mHeight==0, the FBX/glTF case — is
   // written verbatim), or copy the external source file. Creates the parent folder
   // either way; a raw uncompressed texel grid (rare) is left to the format's own ref.
   void emitTexture(const aiTexture* embedded, const std::filesystem::path& target,
                    const std::filesystem::path& externalSource)
   {
      std::error_code ec;
      std::filesystem::create_directories(target.parent_path(), ec);

      if (embedded && embedded->mHeight == 0)
         writeBytes(target, embedded->pcData, embedded->mWidth);
      else if (!embedded)
         std::filesystem::copy_file(externalSource, target, std::filesystem::copy_options::overwrite_existing, ec);
   }

   // Place one referenced texture beside the output so the written .mtl/.dae path
   // resolves. "*N" index refs can't name a file, so are skipped.
   void placeTexture(const aiScene* scene, const std::wstring& ref,
                     const std::filesystem::path& outDir, const std::filesystem::path& srcDir)
   {
      if (ref.empty() || ref.front() == L'*')
         return;

      const std::filesystem::path target {outDir / ref};
      const aiTexture* embedded {scene->GetEmbeddedTexture(toUtf8(ref).c_str())};
      if (!embedded)
         embedded = embeddedByName(scene, target.filename().wstring());

      emitTexture(embedded, target, srcDir / ref);
   }

   // Texture slots worth carrying for a converted asset (classic + metallic-roughness).
   constexpr aiTextureType k_textureTypes[] = {
      aiTextureType_DIFFUSE, aiTextureType_BASE_COLOR, aiTextureType_NORMALS,
      aiTextureType_METALNESS, aiTextureType_DIFFUSE_ROUGHNESS, aiTextureType_EMISSIVE,
      aiTextureType_AMBIENT_OCCLUSION, aiTextureType_LIGHTMAP, aiTextureType_SPECULAR,
      aiTextureType_HEIGHT, aiTextureType_OPACITY
   };

   void collectOne(const aiScene* scene, const aiMaterial* material, aiTextureType type, unsigned int index,
                   const std::filesystem::path& outDir, const std::filesystem::path& srcDir,
                   std::unordered_set<std::wstring>& done)
   {
      aiString path;
      if (material->GetTexture(type, index, &path) != aiReturn_SUCCESS)
         return;

      const std::wstring ref {toWide(path.C_Str())};
      if (done.insert(ref).second)
         placeTexture(scene, ref, outDir, srcDir);
   }

   void collectMaterialTextures(const aiScene* scene, const aiMaterial* material,
                                const std::filesystem::path& outDir, const std::filesystem::path& srcDir,
                                std::unordered_set<std::wstring>& done)
   {
      for (const aiTextureType type : k_textureTypes)
         for (unsigned int i = 0; i < material->GetTextureCount(type); ++i)
            collectOne(scene, material, type, i, outDir, srcDir, done);
   }

   // Make every texture the exported materials cite exist beside the output.
   void writeSidecarTextures(const aiScene* scene, const ModelExportJob& job)
   {
      const std::filesystem::path outDir {std::filesystem::path {job.outputPath}.parent_path()};
      const std::filesystem::path srcDir {std::filesystem::path {job.sourcePath}.parent_path()};

      std::unordered_set<std::wstring> done;
      for (unsigned int m = 0; m < scene->mNumMaterials; ++m)
         collectMaterialTextures(scene, scene->mMaterials[m], outDir, srcDir, done);
   }


   // -------------------------------------------------------------------------
   // Scene preparation and writing
   // -------------------------------------------------------------------------

   // Targets whose writer stores rotations as Euler-angle curves (FBX). Their
   // per-key Euler conversion flails between keys that land on different Euler
   // branches, so those rotation segments get subdivided before export.
   bool formatWritesEulerRotations(std::string_view formatId)
   {
      return formatId == "fbx" || formatId == "fbxa";
   }

   // Re-import the source for exporting, then normalize every clip to one-tick-
   // per-second — exporters disagree about the tick unit of animation keys
   // (COLLADA writes raw ticks as seconds), and seconds is the one timeline all
   // of them get right. The cast is sound: the scene is importer-owned and
   // mutable; ReadFile's constness merely discourages edits Assimp cannot see,
   // and a retime changes no structure.
   const aiScene* readSceneForExport(Assimp::Importer& importer, const ModelExportJob& job, bool embeddingTarget)
   {
      const aiScene* scene = importer.ReadFile(toUtf8(job.sourcePath).c_str(), importFlags(job, embeddingTarget));
      if (scene == nullptr || scene->mRootNode == nullptr)
         return nullptr;

      OAnimationRetimer {}.retimeToSeconds(*const_cast<aiScene*>(scene));
      return scene;
   }

   // Condition rotations for an Euler-writing target — the refiner outlives the
   // Export call and restores the scene's own arrays when it dies — then hand
   // the scene to Assimp's writer for 'job.formatId'.
   bool writeScene(const aiScene& scene, const ModelExportJob& job, ORotationKeyRefiner& refiner)
   {
      if (formatWritesEulerRotations(toUtf8(job.formatId)))
         refiner.refineForEulerExport(const_cast<aiScene&>(scene));

      Assimp::Exporter exporter;   // input scene is right-handed, so no export preprocessing
      return exporter.Export(&scene, toUtf8(job.formatId).c_str(),
                             toUtf8(job.outputPath).c_str(), 0u) == aiReturn_SUCCESS;
   }
}


// -----------------------------------------------------------------------------
// OAssimpModelExporter Implementation
// -----------------------------------------------------------------------------
bool OAssimpModelExporter::exportModel(const ModelExportJob& job) const
{
   const bool embeddingTarget {formatEmbedsTextures(toUtf8(job.formatId))};

   Assimp::Importer importer;     // owns the re-imported scene; freed on scope exit
   ORotationKeyRefiner refiner;   // declared after it: dies FIRST, giving the scene its arrays back
   const aiScene* scene = readSceneForExport(importer, job, embeddingTarget);
   if (scene == nullptr || !writeScene(*scene, job, refiner))
      return false;

   if (job.embedTextures && !embeddingTarget)
      writeSidecarTextures(scene, job);   // OBJ/DAE/glTF-text: place the textures beside the file

   return true;
}
// -----------------------------------------------------------------------------
std::vector<WritableModelFormat> OAssimpModelExporter::exportableFormats(void) const
{
   Assimp::Exporter exporter;
   std::vector<WritableModelFormat> formats;

   const std::size_t count = exporter.GetExportFormatCount();
   for (std::size_t index = 0; index < count; ++index)
      appendFormat(exporter.GetExportFormatDescription(index), formats);

   return formats;
}
// -----------------------------------------------------------------------------
