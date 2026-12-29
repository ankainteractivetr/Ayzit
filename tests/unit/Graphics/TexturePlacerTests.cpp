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

#include "framework/Graphics/ModelConversion/OTexturePlacer.hpp"
#include "support/Assimp.hpp"
#include "support/ModelFiles.hpp"
#include "support/TemporaryDirectory.hpp"

using anka::Graphics::ModelConversion::OTexturePlacer;
using ayzit::Tests::readBytes;
namespace ModelFiles = ayzit::Tests::ModelFiles;

namespace
{
   // Works on scenes the real importer built, in a "source" and an "output" folder.
   class TexturePlacerTest : public testing::Test
   {
      protected:
         aiScene& load(std::wstring_view name, const std::string& content)
         {
            m_source = m_directory.write(std::wstring {L"source\\"} + std::wstring {name}, content);
            m_scene  = const_cast<aiScene*>(m_importer.ReadFile(narrow(m_source).c_str(), aiProcess_Triangulate));
            return *m_scene;
         }

         aiScene& loadTextured(const std::string& reference)
         {
            m_directory.write(L"source\\model.mtl", ModelFiles::quadMtl(reference));
            return load(L"model.obj", ModelFiles::quadObj());
         }

         void place(void) const
         {
            OTexturePlacer {}.placeBesideOutput(*m_scene, m_source, m_directory.file(L"output\\result.dae"));
         }

         // The first texture reference of the scene, as a writer would see it.
         std::string reference(void) const
         {
            for (unsigned int m {0}; m < m_scene->mNumMaterials; ++m)
               for (const aiTextureType type : {aiTextureType_DIFFUSE, aiTextureType_BASE_COLOR})
                  if (aiString path; m_scene->mMaterials[m]->GetTexture(type, 0, &path) == aiReturn_SUCCESS)
                     return path.C_Str();
            return {};
         }

         std::string output(std::wstring_view name) const { return readBytes(m_directory.file(std::wstring {L"output\\"} + std::wstring {name})); }

         static std::string narrow(const std::wstring& path) { return std::filesystem::path {path}.string(); }

         const std::string                m_image {ModelFiles::solidBmp(2, 2, 9, 8, 7)};
         ayzit::Tests::TemporaryDirectory m_directory;
         Assimp::Importer                 m_importer;
         aiScene*                         m_scene {nullptr};
         std::wstring                     m_source;
   };
}

// ---------------------------------------------------------------------------------------
// Placing files
// ---------------------------------------------------------------------------------------

TEST_F(TexturePlacerTest, CopiesTheImageAndKeepsTheRelativeLayout)
{
   m_directory.write(L"source\\maps\\skin.bmp", m_image);
   loadTextured("maps/skin.bmp");
   place();

   EXPECT_EQ("maps/skin.bmp", reference());
   EXPECT_EQ(m_image, output(L"maps\\skin.bmp"));
}

// "../" would write outside the folder the user chose.
TEST_F(TexturePlacerTest, ReferencesThatEscapeAreFlattened)
{
   m_directory.write(L"shared\\skin.bmp", m_image);
   loadTextured("../shared/skin.bmp");
   place();

   EXPECT_EQ("skin.bmp", reference());
   EXPECT_EQ(m_image, output(L"skin.bmp"));
}

TEST_F(TexturePlacerTest, AbsolutePathsBecomeRelative)
{
   const std::wstring image {m_directory.write(L"elsewhere\\skin.bmp", m_image)};
   loadTextured(narrow(image));
   place();

   EXPECT_EQ("skin.bmp", reference());
   EXPECT_EQ(m_image, output(L"skin.bmp"));
}

TEST_F(TexturePlacerTest, AMissingImageLeavesTheReference)
{
   loadTextured("gone.bmp");
   place();

   EXPECT_EQ("gone.bmp", reference());
   EXPECT_TRUE(output(L"gone.bmp").empty());
}

// Somebody else's file of the same name must survive a conversion into its folder.
TEST_F(TexturePlacerTest, NeverOverwritesDifferentContent)
{
   m_directory.write(L"source\\skin.bmp", m_image);
   m_directory.write(L"output\\skin.bmp", "precious");
   m_directory.write(L"output\\skin_2.bmp", "also precious");
   loadTextured("skin.bmp");
   place();

   EXPECT_EQ("skin_3.bmp", reference());
   EXPECT_EQ("precious", output(L"skin.bmp"));
   EXPECT_EQ("also precious", output(L"skin_2.bmp"));
   EXPECT_EQ(m_image, output(L"skin_3.bmp"));
}

TEST_F(TexturePlacerTest, IdenticalContentIsReused)
{
   m_directory.write(L"source\\skin.bmp", m_image);
   m_directory.write(L"output\\skin.bmp", m_image);
   loadTextured("skin.bmp");
   place();

   EXPECT_EQ("skin.bmp", reference());
   EXPECT_FALSE(std::filesystem::exists(m_directory.file(L"output\\skin_2.bmp")));
}

// ---------------------------------------------------------------------------------------
// Embedded images
// ---------------------------------------------------------------------------------------

TEST_F(TexturePlacerTest, EmbeddedImagesAreExtractedByteForByte)
{
   load(L"a.gltf", ModelFiles::animatedGltf());
   place();

   ASSERT_FALSE(reference().empty());
   EXPECT_NE('*', reference().front());
   EXPECT_EQ(ModelFiles::solidBmp(4, 2, 0, 255, 0), readBytes(m_directory.file(L"output\\" + std::filesystem::path {reference()}.wstring())));
}

// ---------------------------------------------------------------------------------------
// Repairing references
// ---------------------------------------------------------------------------------------

TEST_F(TexturePlacerTest, RepairPointsDeadPathsAtTheRealFile)
{
   for (const wchar_t* location : {L"source\\textures\\skin.bmp", L"source\\skin.bmp"}) {
      const std::wstring image {m_directory.write(location, m_image)};
      loadTextured("Q:/artist/skin.bmp");
      OTexturePlacer {}.repairReferences(*m_scene, m_source);
      EXPECT_EQ(image, std::filesystem::path {reference()}.wstring());
   }
}

TEST_F(TexturePlacerTest, RepairKeepsWorkingAndHopelessReferences)
{
   m_directory.write(L"source\\skin.bmp", m_image);
   loadTextured("skin.bmp");
   OTexturePlacer {}.repairReferences(*m_scene, m_source);
   EXPECT_EQ("skin.bmp", reference());

   loadTextured("gone.bmp");
   OTexturePlacer {}.repairReferences(*m_scene, m_source);
   EXPECT_EQ("gone.bmp", reference());
}
