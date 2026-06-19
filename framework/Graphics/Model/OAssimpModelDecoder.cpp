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
#include "OAssimpModelDecoder.hpp"
#include "framework/Graphics/Image/OImageFileReader.hpp"

// <windows.h> (via pch) defines min/max macros; Assimp's headers use the real
// std::min / std::max, so neutralize the macros before including them.
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

#include <assimp/Importer.hpp>
#include <assimp/config.h>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <DirectXMath.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace anka::Graphics::Model;
using namespace DirectX;

using anka::Graphics::Image::DecodedImage;
using anka::Graphics::Image::OImageFileReader;

namespace fs = std::filesystem;


// Assimp plumbing, file-local so it never leaks beyond this translation unit.
namespace
{
   // Direct3D-ready import: left-handed axes / UVs / winding, triangulated and
   // indexed, with generated normals + a tangent basis and per-mesh bounds —
   // the preset a real-time viewer wants from any source format.
   // static_cast: aiProcess_GenBoundingBoxes is 0x80000000, so the OR is a
   // negative int — make the conversion to the unsigned flag word explicit.
   constexpr unsigned int k_postProcess = static_cast<unsigned int>(
      aiProcess_Triangulate              |
      aiProcess_JoinIdenticalVertices    |
      aiProcess_GenSmoothNormals         |
      aiProcess_CalcTangentSpace         |
      aiProcess_GenUVCoords              |
      aiProcess_SortByPType              |
      aiProcess_ImproveCacheLocality     |
      aiProcess_RemoveRedundantMaterials |
      aiProcess_LimitBoneWeights         |   // cap to 4 influences/vertex, renormalized
      aiProcess_GenBoundingBoxes         |
      aiProcess_ConvertToLeftHanded);

   // Assimp leaves ticks-per-second at 0 for formats that omit a rate; 25 fps is
   // its own documented fallback, used so a clip still resolves to a real length.
   constexpr double k_defaultTicksPerSecond {25.0};

   // SortByPType buckets each face kind into its own mesh; on its own that leaves
   // point/line sets as triangle-less, vertex-only meshes the viewer can't draw —
   // they inflate the reported vertex count and burn empty GPU mesh slots. Tell
   // SortByPType to delete those buckets so only triangle meshes reach the model.
   void configureImporter(Assimp::Importer& importer)
   {
      importer.SetPropertyInteger(AI_CONFIG_PP_SBP_REMOVE,
                                  aiPrimitiveType_POINT | aiPrimitiveType_LINE);
   }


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
   // Assimp value types -> DirectXMath storage
   // -------------------------------------------------------------------------

   XMFLOAT3 toFloat3(const aiVector3D& v)
   {
      return {v.x, v.y, v.z};
   }

   XMFLOAT2 toUv(const aiVector3D& v)
   {
      return {v.x, v.y};
   }

   XMFLOAT4 toFloat4(const aiColor4D& c)
   {
      return {c.r, c.g, c.b, c.a};
   }

   // Assimp stores a quaternion (w, x, y, z); DirectXMath expects (x, y, z, w),
   // ready for XMLoadFloat4 → XMMatrixRotationQuaternion in the sampler.
   XMFLOAT4 toQuaternion(const aiQuaternion& q)
   {
      return {q.x, q.y, q.z, q.w};
   }

   // Assimp's aiMatrix4x4 is row-major with column-vector math (translation in
   // the 4th column). Transpose it into the DirectXMath row-vector convention so
   // a consumer loads it straight into an XMMATRIX with no further fix-up.
   XMFLOAT4X4 toMatrix(const aiMatrix4x4& m)
   {
      const XMMATRIX assimp = XMMatrixSet(
         m.a1, m.a2, m.a3, m.a4,
         m.b1, m.b2, m.b3, m.b4,
         m.c1, m.c2, m.c3, m.c4,
         m.d1, m.d2, m.d3, m.d4);

      XMFLOAT4X4 result;
      XMStoreFloat4x4(&result, XMMatrixTranspose(assimp));
      return result;
   }


   // -------------------------------------------------------------------------
   // Geometry: vertices, indices, mesh
   // -------------------------------------------------------------------------

   void readTangents(const aiMesh* mesh, unsigned int i, Vertex& vertex)
   {
      if (!mesh->HasTangentsAndBitangents())
         return;

      vertex.tangent   = toFloat3(mesh->mTangents[i]);
      vertex.bitangent = toFloat3(mesh->mBitangents[i]);
   }

   Vertex makeVertex(const aiMesh* mesh, unsigned int i)
   {
      Vertex vertex;
      vertex.position = toFloat3(mesh->mVertices[i]);

      if (mesh->HasNormals())        vertex.normal = toFloat3(mesh->mNormals[i]);
      if (mesh->HasTextureCoords(0)) vertex.uv     = toUv(mesh->mTextureCoords[0][i]);
      if (mesh->HasVertexColors(0))  vertex.color  = toFloat4(mesh->mColors[0][i]);

      readTangents(mesh, i, vertex);
      return vertex;
   }

   std::vector<Vertex> readVertices(const aiMesh* mesh)
   {
      std::vector<Vertex> vertices;
      vertices.reserve(mesh->mNumVertices);

      for (unsigned int i = 0; i < mesh->mNumVertices; ++i)
         vertices.push_back(makeVertex(mesh, i));

      return vertices;
   }

   void appendFace(const aiFace& face, std::vector<std::uint32_t>& indices)
   {
      if (face.mNumIndices != 3)   // SortByPType isolates non-triangles into their own meshes
         return;

      indices.push_back(face.mIndices[0]);
      indices.push_back(face.mIndices[1]);
      indices.push_back(face.mIndices[2]);
   }

   std::vector<std::uint32_t> readIndices(const aiMesh* mesh)
   {
      std::vector<std::uint32_t> indices;
      indices.reserve(static_cast<std::size_t>(mesh->mNumFaces) * 3);

      for (unsigned int f = 0; f < mesh->mNumFaces; ++f)
         appendFace(mesh->mFaces[f], indices);

      return indices;
   }

   BoundingBox toBounds(const aiAABB& aabb)
   {
      BoundingBox box;
      box.min = toFloat3(aabb.mMin);
      box.max = toFloat3(aabb.mMax);
      return box;
   }

   // Bone name -> its index in Model::bones, so the same bone shared across meshes
   // is registered once and every mesh's weights reference one global palette.
   using BoneMap = std::unordered_map<std::wstring, int>;

   // Intern a bone into the model's global skeleton, returning its index (or
   // k_noNode once the palette cap is hit, so its influences are simply dropped).
   // The node it is driven by is resolved later, once the hierarchy exists.
   int registerBone(const aiBone* bone, Model& model, BoneMap& ids)
   {
      const std::wstring name {toWide(bone->mName.C_Str())};

      const auto found = ids.find(name);
      if (found != ids.end())
         return found->second;

      if (static_cast<int>(model.bones.size()) >= ModelBone::k_maxBones)
         return ModelBone::k_noNode;

      const int id = static_cast<int>(model.bones.size());
      model.bones.push_back({name, ModelBone::k_noNode, toMatrix(bone->mOffsetMatrix)});
      ids.emplace(name, id);
      return id;
   }

   // Drop a (bone, weight) into the vertex's first free influence slot. Assimp's
   // LimitBoneWeights has already capped each vertex to four and renormalized, so
   // overflow never happens; a zero weight or dropped bone is ignored.
   void addInfluence(Vertex& vertex, int boneId, float weight)
   {
      if (boneId < 0 || weight <= 0.0f)
         return;

      const auto id = static_cast<std::uint32_t>(boneId);
      if      (vertex.boneWeights.x == 0.0f) { vertex.boneWeights.x = weight; vertex.boneIndices.x = id; }
      else if (vertex.boneWeights.y == 0.0f) { vertex.boneWeights.y = weight; vertex.boneIndices.y = id; }
      else if (vertex.boneWeights.z == 0.0f) { vertex.boneWeights.z = weight; vertex.boneIndices.z = id; }
      else if (vertex.boneWeights.w == 0.0f) { vertex.boneWeights.w = weight; vertex.boneIndices.w = id; }
   }

   void assignBone(const aiBone* bone, std::vector<Vertex>& vertices, int boneId)
   {
      for (unsigned int w = 0; w < bone->mNumWeights; ++w) {
         const aiVertexWeight& influence = bone->mWeights[w];
         if (influence.mVertexId < vertices.size())
            addInfluence(vertices[influence.mVertexId], boneId, influence.mWeight);
      }
   }

   void assignBones(const aiMesh* mesh, std::vector<Vertex>& vertices, Model& model, BoneMap& ids)
   {
      for (unsigned int b = 0; b < mesh->mNumBones; ++b) {
         const aiBone* bone = mesh->mBones[b];
         assignBone(bone, vertices, registerBone(bone, model, ids));
      }
   }

   Mesh buildMesh(const aiMesh* mesh, Model& model, BoneMap& ids)
   {
      Mesh result;
      result.name          = toWide(mesh->mName.C_Str());
      result.vertices      = readVertices(mesh);
      result.indices       = readIndices(mesh);
      result.materialIndex = static_cast<int>(mesh->mMaterialIndex);
      result.bounds        = toBounds(mesh->mAABB);

      assignBones(mesh, result.vertices, model, ids);
      return result;
   }

   // Kept 1:1 with scene->mMeshes so node mesh-indices stay valid. The shared bone
   // map threads through every mesh so the skeleton it fills stays global.
   void buildMeshes(const aiScene* scene, Model& model)
   {
      BoneMap ids;
      model.meshes.reserve(scene->mNumMeshes);

      for (unsigned int i = 0; i < scene->mNumMeshes; ++i)
         model.meshes.push_back(buildMesh(scene->mMeshes[i], model, ids));
   }


   // -------------------------------------------------------------------------
   // Textures: decode (external via the image reader, embedded in memory)
   // -------------------------------------------------------------------------

   std::byte premultiply(unsigned char channel, unsigned char alpha)
   {
      return static_cast<std::byte>((static_cast<unsigned int>(channel) * alpha + 127) / 255);
   }

   void writeTexel(const aiTexel& texel, std::byte* out)
   {
      out[0] = premultiply(texel.b, texel.a);
      out[1] = premultiply(texel.g, texel.a);
      out[2] = premultiply(texel.r, texel.a);
      out[3] = static_cast<std::byte>(texel.a);
   }

   // Uncompressed embedded texture: an aiTexel grid (BGRA, straight alpha) ->
   // the framework's premultiplied-BGRA DecodedImage.
   DecodedImage embeddedRaw(const aiTexture* texture)
   {
      const std::size_t count = static_cast<std::size_t>(texture->mWidth) * texture->mHeight;
      std::vector<std::byte> pixels(count * 4);

      for (std::size_t i = 0; i < count; ++i)
         writeTexel(texture->pcData[i], &pixels[i * 4]);

      return {std::move(pixels), texture->mWidth, texture->mHeight, texture->mWidth * 4};
   }

   // mHeight == 0 marks a compressed blob (PNG/JPG/...) of mWidth bytes.
   DecodedImage decodeEmbedded(const aiTexture* texture)
   {
      if (texture->mHeight != 0)
         return embeddedRaw(texture);

      const auto* bytes = reinterpret_cast<const std::byte*>(texture->pcData);
      return OImageFileReader::getInstance().readMemory(bytes, texture->mWidth);
   }

   // Candidate locations for an external texture, in priority order. An FBX often stores
   // an absolute artist-machine path or a subfolder that does not exist on the consumer's
   // machine, so beyond the path as written we also look for the file (by name) beside the
   // model and in a sibling "textures" folder -- the robust resolution Assimp's own viewer
   // uses, so a model whose maps sit next to it just works.
   std::vector<fs::path> textureCandidates(const fs::path& baseDir, const fs::path& reference)
   {
      std::vector<fs::path> candidates;
      candidates.push_back(reference.is_absolute() ? reference : baseDir / reference);
      candidates.push_back(baseDir / reference.filename());
      candidates.push_back(baseDir / L"textures" / reference.filename());

      return candidates;
   }

   DecodedImage decodeExternal(const fs::path& baseDir, const aiString& reference)
   {
      const fs::path requested {toWide(reference.C_Str())};

      for (const fs::path& candidate : textureCandidates(baseDir, requested)) {
         DecodedImage image = OImageFileReader::getInstance().read(candidate.wstring());
         if (!image.empty())
            return image;
      }
      return {};
   }

   DecodedImage decodeTexture(const aiScene* scene, const fs::path& baseDir, const aiString& reference)
   {
      if (const aiTexture* embedded = scene->GetEmbeddedTexture(reference.C_Str()))
         return decodeEmbedded(embedded);

      return decodeExternal(baseDir, reference);
   }


   // -------------------------------------------------------------------------
   // Textures: de-duplicating store + per-material slot resolution
   // -------------------------------------------------------------------------

   int findTexture(const Model& model, const std::wstring& source)
   {
      for (std::size_t i = 0; i < model.textures.size(); ++i)
         if (model.textures[i].source == source)
            return static_cast<int>(i);

      return Material::k_noTexture;
   }

   int storeTexture(const aiScene* scene, const fs::path& baseDir, const aiString& reference,
                    const std::wstring& source, Model& model)
   {
      DecodedImage image = decodeTexture(scene, baseDir, reference);
      if (image.empty())
         return Material::k_noTexture;

      model.textures.push_back({source, std::move(image)});
      return static_cast<int>(model.textures.size() - 1);
   }

   // The same file referenced by many materials is decoded once (keyed by source).
   int resolveTexture(const aiScene* scene, const fs::path& baseDir, const aiString& reference, Model& model)
   {
      const std::wstring source {toWide(reference.C_Str())};

      const int existing = findTexture(model, source);
      return existing != Material::k_noTexture
         ? existing
         : storeTexture(scene, baseDir, reference, source, model);
   }


   // -------------------------------------------------------------------------
   // Materials: factors + texture slots, normalized to metallic-roughness
   // -------------------------------------------------------------------------

   struct SlotMapping
   {
      TextureSlot   slot;
      aiTextureType primary;
      aiTextureType fallback;
   };

   // glTF channels first, legacy equivalents as the fallback, so OBJ/FBX and
   // glTF land in the same slots.
   constexpr SlotMapping k_slotMappings[] = {
      {TextureSlot::BaseColor,         aiTextureType_BASE_COLOR,        aiTextureType_DIFFUSE},
      {TextureSlot::Normal,            aiTextureType_NORMALS,           aiTextureType_HEIGHT},
      {TextureSlot::MetallicRoughness, aiTextureType_METALNESS,         aiTextureType_DIFFUSE_ROUGHNESS},
      {TextureSlot::Emissive,          aiTextureType_EMISSIVE,          aiTextureType_EMISSION_COLOR},
      {TextureSlot::Occlusion,         aiTextureType_AMBIENT_OCCLUSION, aiTextureType_LIGHTMAP},
      {TextureSlot::Height,            aiTextureType_DISPLACEMENT,      aiTextureType_DISPLACEMENT},
   };

   bool firstTexturePath(const aiMaterial* material, const SlotMapping& mapping, aiString& path)
   {
      if (material->GetTexture(mapping.primary, 0, &path) == AI_SUCCESS)
         return true;

      return material->GetTexture(mapping.fallback, 0, &path) == AI_SUCCESS;
   }

   void assignTextures(const aiScene* scene, const aiMaterial* source, const fs::path& baseDir,
                       Material& material, Model& model)
   {
      for (const SlotMapping& mapping : k_slotMappings) {
         aiString reference;
         if (firstTexturePath(source, mapping, reference))
            material.textures[static_cast<std::size_t>(mapping.slot)] =
               resolveTexture(scene, baseDir, reference, model);
      }
   }

   XMFLOAT4 readBaseColor(const aiMaterial* source)
   {
      aiColor4D base;
      if (source->Get(AI_MATKEY_BASE_COLOR, base) == AI_SUCCESS)
         return toFloat4(base);

      aiColor3D diffuse {1.0f, 1.0f, 1.0f};
      source->Get(AI_MATKEY_COLOR_DIFFUSE, diffuse);
      return {diffuse.r, diffuse.g, diffuse.b, 1.0f};
   }

   XMFLOAT4 readEmissive(const aiMaterial* source)
   {
      aiColor3D emissive {0.0f, 0.0f, 0.0f};
      source->Get(AI_MATKEY_COLOR_EMISSIVE, emissive);
      return {emissive.r, emissive.g, emissive.b, 1.0f};
   }

   float readScalar(const aiMaterial* source, const char* key, unsigned int type, unsigned int index, float fallback)
   {
      float value {fallback};
      source->Get(key, type, index, value);   // leaves 'value' untouched when the key is absent
      return value;
   }

   bool readTwoSided(const aiMaterial* source)
   {
      int twoSided {0};
      source->Get(AI_MATKEY_TWOSIDED, twoSided);
      return twoSided != 0;
   }

   void readFactors(const aiMaterial* source, Material& material)
   {
      material.baseColor   = readBaseColor(source);
      material.emissive    = readEmissive(source);
      material.metallic    = readScalar(source, AI_MATKEY_METALLIC_FACTOR, 0.0f);
      material.roughness   = readScalar(source, AI_MATKEY_ROUGHNESS_FACTOR, 1.0f);
      material.opacity     = readScalar(source, AI_MATKEY_OPACITY, 1.0f);
      material.doubleSided = readTwoSided(source);
   }

   std::wstring materialName(const aiMaterial* source)
   {
      aiString name;
      source->Get(AI_MATKEY_NAME, name);
      return toWide(name.C_Str());
   }

   Material buildMaterial(const aiScene* scene, const aiMaterial* source, const fs::path& baseDir, Model& model)
   {
      Material material;
      material.name = materialName(source);

      readFactors(source, material);
      assignTextures(scene, source, baseDir, material, model);
      return material;
   }

   void buildMaterials(const aiScene* scene, const fs::path& baseDir, Model& model)
   {
      model.materials.reserve(scene->mNumMaterials);

      for (unsigned int i = 0; i < scene->mNumMaterials; ++i)
         model.materials.push_back(buildMaterial(scene, scene->mMaterials[i], baseDir, model));
   }


   // -------------------------------------------------------------------------
   // Animations (per-node TRS keyframe channels + resolved length)
   // -------------------------------------------------------------------------

   // Node name -> index in Model::nodes, so an animation channel (which names its
   // node) and a bone (likewise) resolve to the node that drives them. First entry
   // wins on the rare duplicate name, matching how a tree walk would bind it.
   using NodeIndex = std::unordered_map<std::wstring, int>;

   NodeIndex indexNodes(const Model& model)
   {
      NodeIndex index;
      for (std::size_t i = 0; i < model.nodes.size(); ++i)
         index.emplace(model.nodes[i].name, static_cast<int>(i));

      return index;
   }

   double ticksPerSecond(const aiAnimation* animation)
   {
      return animation->mTicksPerSecond > 0.0 ? animation->mTicksPerSecond : k_defaultTicksPerSecond;
   }

   std::chrono::milliseconds clipDuration(const aiAnimation* animation)
   {
      const double seconds = animation->mDuration / ticksPerSecond(animation);
      return std::chrono::milliseconds {static_cast<long long>(seconds * 1000.0)};
   }

   void readPositionKeys(const aiNodeAnim* source, AnimationChannel& channel)
   {
      channel.positions.reserve(source->mNumPositionKeys);
      for (unsigned int k = 0; k < source->mNumPositionKeys; ++k)
         channel.positions.push_back({source->mPositionKeys[k].mTime, toFloat3(source->mPositionKeys[k].mValue)});
   }

   void readRotationKeys(const aiNodeAnim* source, AnimationChannel& channel)
   {
      channel.rotations.reserve(source->mNumRotationKeys);
      for (unsigned int k = 0; k < source->mNumRotationKeys; ++k)
         channel.rotations.push_back({source->mRotationKeys[k].mTime, toQuaternion(source->mRotationKeys[k].mValue)});
   }

   void readScaleKeys(const aiNodeAnim* source, AnimationChannel& channel)
   {
      channel.scales.reserve(source->mNumScalingKeys);
      for (unsigned int k = 0; k < source->mNumScalingKeys; ++k)
         channel.scales.push_back({source->mScalingKeys[k].mTime, toFloat3(source->mScalingKeys[k].mValue)});
   }

   // One channel per animated node, dropped if the file names a node the hierarchy
   // does not hold (so the clip never references a node out of range).
   void appendChannel(const aiNodeAnim* source, const NodeIndex& nodes, ModelAnimationClip& clip)
   {
      const auto node = nodes.find(toWide(source->mNodeName.C_Str()));
      if (node == nodes.end())
         return;

      AnimationChannel channel;
      channel.node = node->second;
      readPositionKeys(source, channel);
      readRotationKeys(source, channel);
      readScaleKeys(source, channel);
      clip.channels.push_back(std::move(channel));
   }

   void fillClipInfo(const aiAnimation* animation, ModelAnimationClip& clip)
   {
      clip.name           = toWide(animation->mName.C_Str());
      clip.duration       = clipDuration(animation);
      clip.durationTicks  = animation->mDuration;
      clip.ticksPerSecond = ticksPerSecond(animation);
   }

   ModelAnimationClip buildClip(const aiAnimation* animation, const NodeIndex& nodes)
   {
      ModelAnimationClip clip;
      fillClipInfo(animation, clip);

      clip.channels.reserve(animation->mNumChannels);
      for (unsigned int c = 0; c < animation->mNumChannels; ++c)
         appendChannel(animation->mChannels[c], nodes, clip);

      return clip;
   }

   void buildAnimations(const aiScene* scene, const NodeIndex& nodes, Model& model)
   {
      model.animations.reserve(scene->mNumAnimations);

      for (unsigned int i = 0; i < scene->mNumAnimations; ++i)
         model.animations.push_back(buildClip(scene->mAnimations[i], nodes));
   }


   // -------------------------------------------------------------------------
   // Node hierarchy + world-space scene bounds
   // -------------------------------------------------------------------------

   std::array<XMFLOAT3, 8> cornersOf(const BoundingBox& box)
   {
      const XMFLOAT3 lo = box.min;
      const XMFLOAT3 hi = box.max;

      return { XMFLOAT3 {lo.x, lo.y, lo.z}, XMFLOAT3 {hi.x, lo.y, lo.z},
               XMFLOAT3 {lo.x, hi.y, lo.z}, XMFLOAT3 {hi.x, hi.y, lo.z},
               XMFLOAT3 {lo.x, lo.y, hi.z}, XMFLOAT3 {hi.x, lo.y, hi.z},
               XMFLOAT3 {lo.x, hi.y, hi.z}, XMFLOAT3 {hi.x, hi.y, hi.z} };
   }

   // World-transform a point (row-vector v * M), matching the row-vector matrices
   // toMatrix() produces.
   XMFLOAT3 transformPoint(const XMMATRIX& world, const XMFLOAT3& point)
   {
      XMFLOAT3 result;
      XMStoreFloat3(&result, XMVector3TransformCoord(XMLoadFloat3(&point), world));

      return result;
   }

   void expandWorld(const BoundingBox& local, const XMMATRIX& world, BoundingBox& target)
   {
      for (const XMFLOAT3& corner : cornersOf(local))
         target.expand(transformPoint(world, corner));
   }

   void accumulateBounds(const aiNode* node, const XMMATRIX& world, Model& model)
   {
      for (unsigned int i = 0; i < node->mNumMeshes; ++i) {
         const BoundingBox& local = model.meshes[node->mMeshes[i]].bounds;
         if (local.valid())
            expandWorld(local, world, model.bounds);
      }
   }

   ModelNode makeNode(const aiNode* node, int parentIndex, const XMFLOAT4X4& local)
   {
      ModelNode result;
      result.name           = toWide(node->mName.C_Str());
      result.localTransform = local;
      result.parent         = parentIndex;
      result.meshes.assign(node->mMeshes, node->mMeshes + node->mNumMeshes);
      return result;
   }

   std::uint32_t traverse(const aiNode* node, int parentIndex, const XMMATRIX& parentWorld, Model& model)
   {
      const XMFLOAT4X4 local = toMatrix(node->mTransformation);
      const XMMATRIX   world = XMMatrixMultiply(XMLoadFloat4x4(&local), parentWorld);

      const auto index = static_cast<std::uint32_t>(model.nodes.size());
      model.nodes.push_back(makeNode(node, parentIndex, local));
      accumulateBounds(node, world, model);

      for (unsigned int i = 0; i < node->mNumChildren; ++i) {
         const std::uint32_t child = traverse(node->mChildren[i], static_cast<int>(index), world, model);
         model.nodes[index].children.push_back(child);   // re-index: traverse may have grown the vector
      }

      return index;
   }


   // -------------------------------------------------------------------------
   // Scene assembly + validation
   // -------------------------------------------------------------------------

   std::wstring formatLabel(const std::wstring& path)
   {
      std::wstring extension {fs::path {path}.extension().wstring()};   // L".obj"
      if (!extension.empty())
         extension.erase(0, 1);

      for (wchar_t& ch : extension)
         ch = static_cast<wchar_t>(std::towupper(ch));

      return extension;
   }

   // Bind each bone to the node that moves it (shared name); an unmatched bone
   // keeps k_noNode and the sampler leaves its vertices at rest.
   void resolveBoneNodes(const NodeIndex& nodes, Model& model)
   {
      for (ModelBone& bone : model.bones) {
         const auto node = nodes.find(bone.name);
         bone.node = node != nodes.end() ? node->second : ModelBone::k_noNode;
      }
   }

   // inverse(root local transform): the constant that returns a posed skeleton to
   // model space (Assimp's globalInverse). Identity when there is no hierarchy.
   XMFLOAT4X4 computeGlobalInverse(const Model& model)
   {
      XMFLOAT4X4 result;
      XMStoreFloat4x4(&result, XMMatrixIdentity());
      if (model.nodes.empty())
         return result;

      const XMMATRIX root = XMLoadFloat4x4(&model.nodes[0].localTransform);
      XMStoreFloat4x4(&result, XMMatrixInverse(nullptr, root));
      return result;
   }

   // Everything that depends on the finished node hierarchy: bind bones to nodes,
   // read the keyframe channels (which name their nodes), and cache globalInverse.
   void resolveSkeleton(const aiScene* scene, Model& model)
   {
      const NodeIndex nodes = indexNodes(model);

      resolveBoneNodes(nodes, model);
      buildAnimations(scene, nodes, model);
      model.globalInverseTransform = computeGlobalInverse(model);
   }

   void fillModel(const aiScene* scene, const std::wstring& path, Model& model)
   {
      model.sourcePath = path;
      model.formatName = formatLabel(path);

      const fs::path baseDir = fs::path {path}.parent_path();
      buildMeshes(scene, model);
      buildMaterials(scene, baseDir, model);
      traverse(scene->mRootNode, ModelNode::k_noParent, XMMatrixIdentity(), model);
      resolveSkeleton(scene, model);
   }

   bool usable(const aiScene* scene)
   {
      if (!scene || !scene->mRootNode)
         return false;

      if (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE)
         return false;

      return scene->mNumMeshes > 0;
   }


   // -------------------------------------------------------------------------
   // Supported-extension enumeration
   // -------------------------------------------------------------------------

   // Each token is "*.ext" — or, for Ogre, the double-barrelled "*.mesh.xml".
   // Keep only the final ".ext" (".xml" there): the single-dot form a file
   // picker accepts and a last-extension match expects. rfind, not find, so the
   // inner dot is dropped rather than smuggled into the registered extension.
   void appendExtension(const std::string& token, std::vector<std::wstring>& out)
   {
      const std::size_t dot = token.rfind('.');
      if (dot != std::string::npos)
         out.push_back(toWide(token.substr(dot).c_str()));
   }

   std::vector<std::wstring> parseExtensionList(const aiString& list)
   {
      std::vector<std::wstring> extensions;
      std::stringstream stream {list.C_Str()};   // "*.obj;*.fbx;*.gltf;..."

      for (std::string token; std::getline(stream, token, ';'); )
         appendExtension(token, extensions);

      return extensions;
   }
}


// -----------------------------------------------------------------------------
// OAssimpModelDecoder Implementation
// -----------------------------------------------------------------------------
bool OAssimpModelDecoder::decode(const std::wstring& path, Model& model) const
{
   Assimp::Importer importer;   // owns the scene; freed on scope exit
   configureImporter(importer);

   const aiScene* scene = importer.ReadFile(toUtf8(path).c_str(), k_postProcess);
   if (!usable(scene))
      return false;

   fillModel(scene, path, model);
   return !model.empty();
}
// -----------------------------------------------------------------------------
std::vector<std::wstring> OAssimpModelDecoder::extensions(void) const
{
   Assimp::Importer importer;

   aiString list;
   importer.GetExtensionList(list);

   return parseExtensionList(list);
}
// -----------------------------------------------------------------------------
