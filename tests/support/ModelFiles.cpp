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

#include "support/ModelFiles.hpp"

#include <wincrypt.h>

#include <span>

namespace
{
   // ---------------------------------------------------------------------------------------
   // Bytes
   // ---------------------------------------------------------------------------------------

   template <typename Value>
   void append(std::string& bytes, std::initializer_list<Value> values)
   {
      for (const Value value : values)
         bytes.append(reinterpret_cast<const char*>(&value), sizeof(value));
   }

   std::string base64(const std::string& bytes)
   {
      DWORD       size {0};
      const auto* data = reinterpret_cast<const BYTE*>(bytes.data());
      const auto  length = static_cast<DWORD>(bytes.size());
      CryptBinaryToStringA(data, length, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &size);
      std::string text(size, '\0');
      CryptBinaryToStringA(data, length, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, text.data(), &size);
      text.resize(size);

      return text;
   }

   std::string number(std::size_t value) { return std::to_string(value); }

   // ---------------------------------------------------------------------------------------
   // glTF
   // ---------------------------------------------------------------------------------------

   // Collects binary blocks and the JSON of the views and accessors that describe them.
   class GltfBuffer final
   {
      public:
         // Appends one accessor over 'bytes'; returns nothing because indices follow call order.
         void add(const std::string& bytes, int componentType, std::size_t count, const char* type, const std::string& extra = {})
         {
            const std::string separator {m_views.empty() ? "" : ","};
            m_views     += separator + R"({"buffer":0,"byteOffset":)" + number(m_bytes.size()) + R"(,"byteLength":)" + number(bytes.size()) + "}";
            m_accessors += separator + R"({"bufferView":)" + number(m_count++) + R"(,"componentType":)" + std::to_string(componentType)
                         + R"(,"count":)" + number(count) + R"(,"type":")" + type + '"' + extra + "}";
            m_bytes     += bytes;
         }

         std::string json(void) const
         {
            return R"("buffers":[{"byteLength":)" + number(m_bytes.size()) + R"(,"uri":"data:application/octet-stream;base64,)" + base64(m_bytes)
                 + R"("}],"bufferViews":[)" + m_views + R"(],"accessors":[)" + m_accessors + "]";
         }

      private:
         std::string m_bytes;
         std::string m_views;
         std::string m_accessors;
         std::size_t m_count {0};
   };

   constexpr int k_float {5126};
   constexpr int k_uint16 {5123};
   constexpr int k_uint8 {5121};

   std::string floats(std::initializer_list<float> values)
   {
      std::string bytes;
      append(bytes, values);
      return bytes;
   }

   // Accessors 0 and 1: positions and indices of the triangle (0,0,0) (1,0,0) (0,1,0).
   void addTriangle(GltfBuffer& buffer)
   {
      std::string indices;
      append<std::uint16_t>(indices, {0, 1, 2, 0});   // the fourth pads to four bytes
      buffer.add(floats({0, 0, 0, 1, 0, 0, 0, 1, 0}), k_float, 3, "VEC3", R"(,"min":[0,0,0],"max":[1,1,0])");
      buffer.add(indices, k_uint16, 3, "SCALAR");
   }

   // Accessors 2 to 5: uv, joints, weights and inverse bind matrices.
   void addSkin(GltfBuffer& buffer)
   {
      std::string joints;
      append<std::uint8_t>(joints, {0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0});
      buffer.add(floats({0, 0, 1, 0, 0, 1}), k_float, 3, "VEC2");
      buffer.add(joints, k_uint8, 3, "VEC4");
      buffer.add(floats({1, 0, 0, 0, 0.5f, 0.5f, 0, 0, 1, 0, 0, 0}), k_float, 3, "VEC4");
      buffer.add(floats({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -1, 0, 1}), k_float, 2, "MAT4");
   }

   // Accessors 6 to 8: key times, Knee rotations, Hip translations.
   void addClip(GltfBuffer& buffer)
   {
      constexpr float k_half {0.70710678f};
      buffer.add(floats({0, 1, 2}), k_float, 3, "SCALAR", R"(,"min":[0],"max":[2])");
      buffer.add(floats({0, 0, 0, 1, 0, 0, k_half, k_half, 0, 0, 0, 1}), k_float, 3, "VEC4");
      buffer.add(floats({0, 0, 0, 2, 0, 0, 4, 0, 0}), k_float, 3, "VEC3");
   }

   const char* const k_animatedBody {R"("asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],
      "nodes":[{"name":"Armature","children":[1,3]},{"name":"Hip","children":[2]},{"name":"Knee","translation":[0,1,0]},{"name":"Body","mesh":0,"skin":0}],
      "meshes":[{"name":"Tri","primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":2,"JOINTS_0":3,"WEIGHTS_0":4},"indices":1,"material":0}]}],
      "skins":[{"inverseBindMatrices":5,"joints":[1,2]}],
      "materials":[{"name":"Skin","doubleSided":true,"emissiveFactor":[0.25,0.5,0.75],
         "pbrMetallicRoughness":{"baseColorFactor":[0.5,0.25,0.125,1],"metallicFactor":0.75,"roughnessFactor":0.5,"baseColorTexture":{"index":0}}}],
      "textures":[{"source":0}],
      "animations":[{"name":"Wave","samplers":[{"input":6,"output":7},{"input":6,"output":8}],
         "channels":[{"sampler":0,"target":{"node":2,"path":"rotation"}},{"sampler":1,"target":{"node":1,"path":"translation"}}]}],)"};
}

std::string ayzit::Tests::ModelFiles::solidBmp(std::uint32_t width, std::uint32_t height, std::uint8_t red, std::uint8_t green, std::uint8_t blue)
{
   const std::uint32_t size {width * height * 4};
   std::string         bytes {"BM"};
   append<std::uint32_t>(bytes, {54 + size, 0, 54, 40, width, height, 32u << 16 | 1u, 0, size, 0, 0, 0, 0});
   for (std::uint32_t i {0}; i < width * height; ++i)
      append<std::uint8_t>(bytes, {blue, green, red, 255});

   return bytes;
}

std::string ayzit::Tests::ModelFiles::quadObj(void)
{
   return "mtllib model.mtl\no quad\n"
          "v 0 0 3\nv 2 0 3\nv 2 1 3\nv 0 1 3\n"
          "vt 0 0\nvt 1 0\nvt 1 0.25\nvt 0 0.25\nvn 0 0 1\n"
          "usemtl paint\nf 1/1/1 2/2/1 3/3/1 4/4/1\n";
}

std::string ayzit::Tests::ModelFiles::quadMtl(const std::string& texture)
{
   return "newmtl paint\nKd 1 0 0\n" + (texture.empty() ? std::string {} : "map_Kd " + texture + "\n");
}

std::string ayzit::Tests::ModelFiles::animatedGltf(void)
{
   GltfBuffer buffer;
   addTriangle(buffer);
   addSkin(buffer);
   addClip(buffer);

   const std::string image {R"("images":[{"mimeType":"image/bmp","uri":"data:image/bmp;base64,)" + base64(solidBmp(4, 2, 0, 255, 0)) + R"("}],)"};
   return "{" + std::string {k_animatedBody} + image + buffer.json() + "}";
}

std::string ayzit::Tests::ModelFiles::animatedX(unsigned int ticksPerSecond)
{
   const std::string rate {ticksPerSecond > 0 ? "AnimTicksPerSecond { " + std::to_string(ticksPerSecond) + "; }\n" : std::string {}};

   return "xof 0303txt 0032\n" + rate + R"(Frame Root { Frame Bone {
      FrameTransformMatrix { 1.0,0.0,0.0,0.0,0.0,1.0,0.0,0.0,0.0,0.0,1.0,0.0,0.0,0.0,0.0,1.0;; }
      Mesh { 3; 0.0;0.0;0.0;, 1.0;0.0;0.0;, 0.0;1.0;0.0;; 1; 3;0,1,2;; } } }
      AnimationSet Wave { Animation { {Bone}
         AnimationKey { 2; 3; 0;3;0.0,0.0,0.0;;, 4800;3;1.0,0.0,0.0;;, 9600;3;0.0,0.0,0.0;;; } } }
   )";
}

std::string ayzit::Tests::ModelFiles::instancedGltf(void)
{
   GltfBuffer buffer;
   addTriangle(buffer);

   return R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0,1]}],
      "nodes":[{"name":"A","mesh":0},{"name":"B","mesh":0,"translation":[10,0,0]}],
      "meshes":[{"name":"Tri","primitives":[{"attributes":{"POSITION":0},"indices":1}]}],)" + buffer.json() + "}";
}
