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
#include "OChannelKeyAligner.hpp"
#include "ORotationKeyRefiner.hpp"
#include "OTextureEmbeddingChoice.hpp"
#include "OTexturePlacer.hpp"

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
#include <assimp/metadata.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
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

   // The texture rule of each format, as this Assimp build writes it. A GLB is a
   // single self-contained file. FBX and text glTF take images either way (the
   // latter inlines them as data URIs). No other writer stores image bytes, so an
   // image embedded in the source is extracted to a real file for those — left
   // alone, most of them cite a meaningless "*0" or a missing name.
   TextureEmbedding textureEmbeddingOf(std::string_view formatId)
   {
      if (formatId == "glb2")
         return TextureEmbedding::Always;

      const bool optional = formatId == "fbx" || formatId == "fbxa" || formatId == "gltf2";
      return optional ? TextureEmbedding::Optional : TextureEmbedding::Never;
   }

   // Assimp's glTF 1.x writers produce damaged files (overlapping buffer data) and
   // the binary one can crash the process, so they are never offered. glTF 2.0 —
   // "gltf2" / "glb2" — writes the same extensions correctly.
   bool formatIsBroken(std::string_view formatId)
   {
      return formatId == "gltf" || formatId == "glb";
   }

   // Skip entries Assimp leaves without an id (defensive — a format with no id
   // can never be requested), and keep everything else verbatim from the build.
   void appendFormat(const aiExportFormatDesc* description, std::vector<WritableModelFormat>& formats)
   {
      if (!description || !description->id || !*description->id || formatIsBroken(description->id))
         return;

      formats.push_back({toWide(description->id), toWide(description->fileExtension),
                         friendlyLabel(*description), formatCarriesAnimations(description->id),
                         textureEmbeddingOf(description->id)});
   }


   // -------------------------------------------------------------------------
   // Import preset for export
   // -------------------------------------------------------------------------

   // textureEmbeddingOf() applied to one job: the user's choice counts only where the
   // format leaves one.
   bool embedsTextures(const ModelExportJob& job, std::string_view formatId)
   {
      OTextureEmbeddingChoice choice {job.embedTextures};
      choice.setFormat(textureEmbeddingOf(formatId));

      return choice.isEmbedding();
   }

   // Formats whose writer loses node transforms (3DS misplaces the parts, 3MF
   // drops them and repeated instances altogether): the hierarchy is baked into
   // the vertices instead. Neither carries animation, so nothing else is lost.
   bool formatLosesNodeTransforms(std::string_view formatId)
   {
      return formatId == "3ds" || formatId == "3mf";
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

   // Assimp's .x writer negates every normal on its way out; negating them first
   // cancels that, so the written model is not lit inside-out.
   void negateNormals(aiScene& scene)
   {
      for (unsigned int m = 0; m < scene.mNumMeshes; ++m) {
         aiMesh& mesh {*scene.mMeshes[m]};
         for (unsigned int v = 0; mesh.HasNormals() && v < mesh.mNumVertices; ++v)
            mesh.mNormals[v] = -mesh.mNormals[v];
      }
   }

   // Re-import the source for exporting. Deliberately minimal: triangulate (most
   // exporters require it) and nothing of the viewer's left-handed / normal /
   // tangent processing, which must not be baked into an exported asset. Every
   // clip is then normalized to one tick per second — exporters disagree about the
   // tick unit of animation keys (COLLADA writes raw ticks as seconds), and seconds
   // is the one timeline all of them get right. The cast is sound: the scene is
   // importer-owned and mutable; ReadFile's constness merely discourages edits
   // Assimp cannot see, and none of ours change its structure.
   aiScene* readSceneForExport(Assimp::Importer& importer, const ModelExportJob& job)
   {
      auto* scene = const_cast<aiScene*>(importer.ReadFile(toUtf8(job.sourcePath).c_str(), aiProcess_Triangulate));
      if (scene == nullptr || scene->mRootNode == nullptr)
         return nullptr;

      OAnimationRetimer {}.retimeToSeconds(*scene, job.sourcePath);
      return scene;
   }

   // Make the textures travel with the model: inlined when the format and the user's
   // choice say so, beside the output otherwise — then images embedded in the source
   // are written out too, so "not embedded" holds whatever the model came from.
   //
   // Inlining is aiProcess_EmbedTextures, which must run on the importer side: Assimp
   // skips already-applied idempotent steps when exporting such a scene.
   aiScene* carryTextures(Assimp::Importer& importer, aiScene* scene, const ModelExportJob& job,
                          std::string_view formatId)
   {
      const OTexturePlacer placer;

      if (embedsTextures(job, formatId)) {
         placer.repairReferences(*scene, job.sourcePath);
         return const_cast<aiScene*>(importer.ApplyPostProcessing(aiProcess_EmbedTextures));
      }

      placer.placeBesideOutput(*scene, job.sourcePath, job.outputPath);
      return scene;
   }

   // glTF is defined in metres, while an FBX without a stated unit is read as
   // centimetres — a converted model would arrive 100 times too small.
   bool needsMetreUnit(const ModelExportJob& job, std::string_view formatId)
   {
      const std::wstring extension {std::filesystem::path {job.sourcePath}.extension().wstring()};
      const bool fromGltf = _wcsicmp(extension.c_str(), L".gltf") == 0
                         || _wcsicmp(extension.c_str(), L".glb")  == 0;

      return fromGltf && (formatId == "fbx" || formatId == "fbxa");
   }

   // Presents the scene to a writer the way that writer can handle it, and undoes
   // it on destruction — the importer must free exactly what it allocated.
   //  - Images already extracted to files are hidden: PBRT's writer fails on them
   //    and COLLADA's would write a second copy.
   //  - A baked single-mesh scene keeps its mesh on the root node, which the 3MF
   //    writer never visits (it reads the root's direct children only, producing an
   //    empty model), so such a root is wrapped in a parent.
   //  - A metre-based scene gets the unit FBX's writer looks for in the metadata;
   //    coordinates and animation stay untouched.
   class ExportView final
   {
      public:

         ExportView(aiScene& scene, bool hideImages, bool wrapRoot, bool inMetres) :
            m_scene {scene}, m_root {scene.mRootNode}, m_imageCount {scene.mNumTextures},
            m_metadata {scene.mMetaData},
            m_metreMetadata {scene.mMetaData ? aiMetadata {*scene.mMetaData} : aiMetadata {}}
         {
            if (inMetres) {
               constexpr double centimetresPerMetre {100.0};
               m_metreMetadata.Add("UnitScaleFactor", centimetresPerMetre);
               m_metreMetadata.Add("OriginalUnitScaleFactor", centimetresPerMetre);
               m_scene.mMetaData = &m_metreMetadata;
            }

            if (hideImages)
               m_scene.mNumTextures = 0;

            if (wrapRoot && m_root->mNumMeshes > 0) {
               m_wrapper.mNumChildren = 1;
               m_wrapper.mChildren    = &m_root;
               m_root->mParent        = &m_wrapper;
               m_scene.mRootNode      = &m_wrapper;
            }
         }

         ~ExportView() noexcept
         {
            m_wrapper.mNumChildren = 0;
            m_wrapper.mChildren    = nullptr;   // not heap memory; the node must not free it
            m_root->mParent        = nullptr;
            m_scene.mRootNode      = m_root;
            m_scene.mNumTextures   = m_imageCount;
            m_scene.mMetaData      = m_metadata;
         }

         ExportView(const ExportView&)            = delete;
         ExportView& operator=(const ExportView&) = delete;

      private:

         aiScene&     m_scene;
         aiNode*      m_root;
         unsigned int m_imageCount;
         aiMetadata*  m_metadata;
         aiMetadata   m_metreMetadata;
         aiNode       m_wrapper;
   };
}


// -----------------------------------------------------------------------------
// OAssimpModelExporter Implementation
// -----------------------------------------------------------------------------
bool OAssimpModelExporter::exportModel(const ModelExportJob& job) const
{
   const std::string formatId {toUtf8(job.formatId)};

   Assimp::Importer importer;     // owns the re-imported scene; freed on scope exit
   ORotationKeyRefiner refiner;   // both declared after it: they die FIRST,
   OChannelKeyAligner aligner;    // giving the scene its own key arrays back

   aiScene* scene = readSceneForExport(importer, job);
   if (scene != nullptr)
      scene = carryTextures(importer, scene, job, formatId);
   if (scene != nullptr && formatLosesNodeTransforms(formatId))
      scene = const_cast<aiScene*>(importer.ApplyPostProcessing(aiProcess_PreTransformVertices));
   if (scene == nullptr)
      return false;

   if (formatWritesEulerRotations(formatId))
      refiner.refineForEulerExport(*scene);
   if (formatId == "collada")
      aligner.alignChannels(*scene);
   if (formatId == "x")
      negateNormals(*scene);

   const ExportView view {*scene, !embedsTextures(job, formatId), formatLosesNodeTransforms(formatId),
                          needsMetreUnit(job, formatId)};

   Assimp::Exporter exporter;   // input scene is right-handed, so no export preprocessing
   return exporter.Export(scene, formatId.c_str(), toUtf8(job.outputPath).c_str(), 0u) == aiReturn_SUCCESS;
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
