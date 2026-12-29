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

#include "framework/Graphics/Animation/OAnimationSampler.hpp"
#include "framework/Graphics/Model/OModelFileReader.hpp"
#include "support/ModelFiles.hpp"
#include "support/ObjectContract.hpp"
#include "support/TemporaryDirectory.hpp"

using namespace DirectX;
using namespace anka::Graphics::Model;
namespace ModelFiles = ayzit::Tests::ModelFiles;

namespace
{
   // The production decoder on real files written by the test.
   class ModelFileReaderTest : public testing::Test
   {
      protected:
         Model read(std::wstring_view name, const std::string& content) const
         {
            return m_reader.read(m_directory.write(name, content));
         }

         // The quad with a material whose map is 'reference'; the image itself goes to 'image'.
         Model readTextured(const std::string& reference, std::wstring_view image) const
         {
            m_directory.write(L"model.mtl", ModelFiles::quadMtl(reference));
            m_directory.write(image, ModelFiles::solidBmp(8, 4, 255, 0, 0));
            return read(L"model.obj", ModelFiles::quadObj());
         }

         ayzit::Tests::TemporaryDirectory m_directory;
         const OModelFileReader&          m_reader {OModelFileReader::getInstance()};
   };
}

TEST_F(ModelFileReaderTest, HonoursTheObjectContract)
{
   EXPECT_EQ(L"ModelFileReaderObject", m_reader.getName());
   ayzit::Tests::expectObjectContract(OModelFileReader::getInstance());
}

// ---------------------------------------------------------------------------------------
// Extensions
// ---------------------------------------------------------------------------------------

TEST_F(ModelFileReaderTest, AdvertisesTheMainstreamFormats)
{
   const std::vector<std::wstring> extensions {m_reader.supportedExtensions()};

   for (const wchar_t* extension : {L".fbx", L".obj", L".gltf", L".glb", L".dae", L".stl", L".ply", L".3ds", L".blend"})
      EXPECT_NE(extensions.end(), std::find(extensions.begin(), extensions.end(), extension)) << extension;
}

// Shell registration and the file picker accept only ".xyz": one dot, lower case, no repeats.
TEST_F(ModelFileReaderTest, ExtensionsAreCleanAndUnique)
{
   std::vector<std::wstring> extensions {m_reader.supportedExtensions()};
   for (const std::wstring& extension : extensions) {
      ASSERT_GT(extension.size(), 1u);
      EXPECT_EQ(0u, extension.rfind(L'.'));
      EXPECT_TRUE(std::none_of(extension.begin(), extension.end(), [](wchar_t c) { return iswupper(c) || iswspace(c); }));
   }

   std::sort(extensions.begin(), extensions.end());
   EXPECT_EQ(extensions.end(), std::adjacent_find(extensions.begin(), extensions.end()));
}

// ---------------------------------------------------------------------------------------
// Unreadable files
// ---------------------------------------------------------------------------------------

TEST_F(ModelFileReaderTest, UnreadableFilesGiveAnEmptyModel)
{
   EXPECT_TRUE(m_reader.read(L"").empty());
   EXPECT_TRUE(m_reader.read(m_directory.file(L"missing.obj")).empty());
   EXPECT_TRUE(m_reader.read(m_directory.path().wstring()).empty());
   EXPECT_TRUE(read(L"empty.obj", "").empty());
   EXPECT_TRUE(read(L"text.fbx", "this is not a model").empty());
   EXPECT_TRUE(read(L"cut.gltf", ModelFiles::animatedGltf().substr(0, 900)).empty());
}

// The importer looks at the content too, so a renamed model still opens.
TEST_F(ModelFileReaderTest, AnUnknownExtensionIsRecognizedByContent)
{
   const Model model {read(L"renamed.xyz123", ModelFiles::quadObj())};

   EXPECT_EQ(4u, model.totalVertices());
   EXPECT_EQ(L"XYZ123", model.formatName);
}

// Points and lines have no triangles to show.
TEST_F(ModelFileReaderTest, AModelWithoutTrianglesIsRejected)
{
   EXPECT_TRUE(read(L"lines.obj", "v 0 0 0\nv 1 0 0\nl 1 2\n").empty());
}

// ---------------------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------------------

TEST_F(ModelFileReaderTest, TriangulatesAndDescribesTheFile)
{
   const std::wstring path {m_directory.write(L"model.obj", ModelFiles::quadObj())};
   const Model        model {m_reader.read(path)};

   ASSERT_EQ(1u, model.meshes.size());
   EXPECT_EQ(4u, model.totalVertices());
   EXPECT_EQ(2u, model.totalTriangles());
   EXPECT_EQ(L"OBJ", model.formatName);
   EXPECT_EQ(path, model.sourcePath);
   EXPECT_FALSE(model.animated());
}

// Direct3D conventions: z is mirrored, v runs downwards and the winding is reversed.
TEST_F(ModelFileReaderTest, ConvertsToLeftHandedCoordinates)
{
   const Mesh mesh {read(L"model.obj", ModelFiles::quadObj()).meshes.at(0)};
   for (const Vertex& vertex : mesh.vertices) {
      EXPECT_FLOAT_EQ(-3.0f, vertex.position.z);
      EXPECT_FLOAT_EQ(-1.0f, vertex.normal.z);
      EXPECT_FLOAT_EQ(1.0f - vertex.position.y * 0.25f, vertex.uv.y);
   }
}

TEST_F(ModelFileReaderTest, TheWindingMatchesTheNormals)
{
   const Mesh mesh {read(L"model.obj", ModelFiles::quadObj()).meshes.at(0)};
   const auto position = [&mesh](std::size_t i) { return XMLoadFloat3(&mesh.vertices[mesh.indices[i]].position); };
   const XMVECTOR face {XMVector3Cross(position(1) - position(0), position(2) - position(0))};

   EXPECT_GT(std::abs(XMVectorGetZ(face)), 0.5f);
   EXPECT_LT(XMVectorGetZ(face), 0.0f);   // clockwise in a left-handed system faces the viewer
}

TEST_F(ModelFileReaderTest, BoundsCoverEveryMesh)
{
   const Model model {read(L"model.obj", ModelFiles::quadObj())};

   EXPECT_FLOAT_EQ(2.0f, model.bounds.size().x);
   EXPECT_FLOAT_EQ(1.0f, model.bounds.size().y);
   EXPECT_FLOAT_EQ(-3.0f, model.bounds.center().z);
}

// Two nodes share one mesh; the scene's extent has to include both placements.
TEST_F(ModelFileReaderTest, InstancesArePlacedByTheirNodes)
{
   const Model model {read(L"instances.gltf", ModelFiles::instancedGltf())};

   EXPECT_EQ(1u, model.meshes.size());
   EXPECT_FLOAT_EQ(11.0f, model.bounds.size().x);
   EXPECT_EQ(2, std::count_if(model.nodes.begin(), model.nodes.end(), [](const ModelNode& node) { return !node.meshes.empty(); }));
}

TEST_F(ModelFileReaderTest, MissingNormalsAreGenerated)
{
   const Model model {read(L"bare.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n")};

   ASSERT_EQ(3u, model.totalVertices());
   EXPECT_FLOAT_EQ(1.0f, std::abs(model.meshes[0].vertices[0].normal.z));
}

TEST_F(ModelFileReaderTest, UnicodePathsWork)
{
   EXPECT_FALSE(read(L"\u015Fekil \u4E2D\\\u0131\u011F.obj", ModelFiles::quadObj()).empty());
}

// ---------------------------------------------------------------------------------------
// Hierarchy
// ---------------------------------------------------------------------------------------

TEST_F(ModelFileReaderTest, NodesAreStoredParentFirst)
{
   const Model model {read(L"a.gltf", ModelFiles::animatedGltf())};
   for (std::size_t i {0}; i < model.nodes.size(); ++i) {
      EXPECT_LT(model.nodes[i].parent, static_cast<int>(i));
      for (const std::uint32_t child : model.nodes[i].children)
         EXPECT_EQ(static_cast<int>(i), model.nodes[child].parent);
   }

   EXPECT_EQ(ModelNode::k_noParent, model.nodes.at(0).parent);
}

TEST_F(ModelFileReaderTest, TheGlobalInverseUndoesTheRoot)
{
   const Model model {read(L"a.gltf", ModelFiles::animatedGltf())};
   const XMMATRIX product {XMLoadFloat4x4(&model.nodes.at(0).localTransform) * XMLoadFloat4x4(&model.globalInverseTransform)};

   for (int row {0}; row < 4; ++row)
      EXPECT_TRUE(XMVector4NearEqual(product.r[row], XMMatrixIdentity().r[row], XMVectorReplicate(1e-5f)));
}

// ---------------------------------------------------------------------------------------
// Materials and textures
// ---------------------------------------------------------------------------------------

TEST_F(ModelFileReaderTest, LegacyMaterialsMapToBaseColor)
{
   m_directory.write(L"model.mtl", ModelFiles::quadMtl());
   const Model     model {read(L"model.obj", ModelFiles::quadObj())};
   const Material& material {model.materials.at(static_cast<std::size_t>(model.meshes.at(0).materialIndex))};

   EXPECT_EQ(L"paint", material.name);
   EXPECT_FLOAT_EQ(1.0f, material.baseColor.x);
   EXPECT_FLOAT_EQ(0.0f, material.baseColor.y);
   EXPECT_FALSE(material.hasTexture(TextureSlot::BaseColor));
}

TEST_F(ModelFileReaderTest, PbrFactorsAreRead)
{
   const Model     model {read(L"a.gltf", ModelFiles::animatedGltf())};
   const Material& material {model.materials.at(0)};

   EXPECT_FLOAT_EQ(0.5f, material.baseColor.x);
   EXPECT_FLOAT_EQ(0.125f, material.baseColor.z);
   EXPECT_FLOAT_EQ(0.75f, material.metallic);
   EXPECT_FLOAT_EQ(0.5f, material.roughness);
   EXPECT_FLOAT_EQ(0.75f, material.emissive.z);
   EXPECT_TRUE(material.doubleSided);
}

struct TextureCase
{
   const char*    reference;
   const wchar_t* location;
};

class TextureLookupTest : public ModelFileReaderTest, public testing::WithParamInterface<TextureCase> {};

TEST_P(TextureLookupTest, FindsTheImage)
{
   const Model model {readTextured(GetParam().reference, GetParam().location)};

   ASSERT_EQ(1u, model.textures.size());
   EXPECT_EQ(8u, model.textures[0].width());
   EXPECT_EQ(4u, model.textures[0].height());
   EXPECT_TRUE(model.materials.at(static_cast<std::size_t>(model.meshes.at(0).materialIndex)).hasTexture(TextureSlot::BaseColor));
}

// As written, or by name beside the model or in "textures" when the artist's path is dead.
INSTANTIATE_TEST_CASE_P(Places, TextureLookupTest, testing::Values(
   TextureCase {"skin.bmp", L"skin.bmp"},
   TextureCase {"maps/skin.bmp", L"maps\\skin.bmp"},
   TextureCase {"maps/skin.bmp", L"skin.bmp"},
   TextureCase {"skin.bmp", L"textures\\skin.bmp"},
   TextureCase {"Q:/artist/project/skin.bmp", L"skin.bmp"},
   TextureCase {"Q:\\artist\\project\\skin.bmp", L"textures\\skin.bmp"}), );

TEST_F(ModelFileReaderTest, AMissingTextureLeavesTheSlotEmpty)
{
   const Model model {readTextured("gone.bmp", L"other.bmp")};

   EXPECT_FALSE(model.empty());
   EXPECT_TRUE(model.textures.empty());
}

TEST_F(ModelFileReaderTest, EmbeddedTexturesAreDecoded)
{
   const Model model {read(L"a.gltf", ModelFiles::animatedGltf())};

   ASSERT_EQ(1u, model.textures.size());
   EXPECT_EQ(4u, model.textures[0].width());
   EXPECT_EQ(2u, model.textures[0].height());
   EXPECT_EQ(255, static_cast<int>(reinterpret_cast<const std::uint8_t*>(model.textures[0].image.pixels())[1]));   // green in BGRA
}

TEST_F(ModelFileReaderTest, ASharedTextureIsDecodedOnce)
{
   m_directory.write(L"model.mtl", "newmtl a\nmap_Kd skin.bmp\nnewmtl b\nKd 0 1 0\nmap_Kd skin.bmp\n");
   m_directory.write(L"skin.bmp", ModelFiles::solidBmp(2, 2, 1, 2, 3));
   const Model model {read(L"two.obj", "mtllib model.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nv 1 1 0\nvt 0 0\nusemtl a\nf 1/1 2/1 3/1\nusemtl b\nf 2/1 4/1 3/1\n")};

   EXPECT_EQ(2u, model.meshes.size());
   EXPECT_EQ(1u, model.textures.size());
}

// ---------------------------------------------------------------------------------------
// Skinning and animation
// ---------------------------------------------------------------------------------------

TEST_F(ModelFileReaderTest, BonesAreBoundToTheirNodes)
{
   const Model model {read(L"a.gltf", ModelFiles::animatedGltf())};

   ASSERT_EQ(2u, model.bones.size());
   for (const ModelBone& bone : model.bones)
      EXPECT_EQ(bone.name, model.nodes.at(static_cast<std::size_t>(bone.node)).name);
   EXPECT_TRUE(model.animated());
}

TEST_F(ModelFileReaderTest, VertexWeightsSumToOne)
{
   const Model model {read(L"a.gltf", ModelFiles::animatedGltf())};
   for (const Vertex& vertex : model.meshes.at(0).vertices) {
      const XMFLOAT4& weights {vertex.boneWeights};
      EXPECT_NEAR(1.0f, weights.x + weights.y + weights.z + weights.w, 1e-5f);
   }
}

TEST_F(ModelFileReaderTest, ClipsKeepTheirRealLength)
{
   const Model               model {read(L"a.gltf", ModelFiles::animatedGltf())};
   const ModelAnimationClip& clip {model.animations.at(0)};

   EXPECT_EQ(L"Wave", clip.name);
   EXPECT_EQ(2'000, clip.duration.count());
   EXPECT_NEAR(2.0, clip.durationTicks / clip.ticksPerSecond, 1e-6);
   EXPECT_EQ(2u, clip.channels.size());
}

// DirectX defines 4800 ticks per second for a file that states no rate.
TEST_F(ModelFileReaderTest, AClipWithoutARateUsesTheDefaultOfItsFormat)
{
   const Model model {read(L"a.x", ModelFiles::animatedX(0))};

   ASSERT_EQ(1u, model.animations.size());
   EXPECT_EQ(4800.0, model.animations[0].ticksPerSecond);
   EXPECT_EQ(2'000, model.animations[0].duration.count());
}

TEST_F(ModelFileReaderTest, AStatedRateWinsOverTheDefault)
{
   const Model model {read(L"a.x", ModelFiles::animatedX(2'400))};

   ASSERT_EQ(1u, model.animations.size());
   EXPECT_EQ(4'000, model.animations[0].duration.count());
}

// End to end: decode, sample, skin. After one second Hip stands at x = 2 and Knee is turned.
TEST_F(ModelFileReaderTest, TheDecodedClipPosesTheSkeleton)
{
   const Model model {read(L"a.gltf", ModelFiles::animatedGltf())};
   anka::Graphics::Animation::SkeletonPose pose;
   anka::Graphics::Animation::OAnimationSampler {}.pose(anka::Graphics::Animation::buildSkeleton(model), 0, 1.0, pose);
   const auto knee = std::find_if(model.nodes.begin(), model.nodes.end(), [](const ModelNode& node) { return node.name == L"Knee"; });
   const XMFLOAT4X4& world {pose.nodeGlobals.at(static_cast<std::size_t>(knee - model.nodes.begin()))};

   EXPECT_NEAR(2.0f, world._41, 1e-3f);
   EXPECT_NEAR(1.0f, world._42, 1e-3f);
   EXPECT_NEAR(1.0f, std::abs(world._12), 1e-3f);   // its x axis now points along y
}
