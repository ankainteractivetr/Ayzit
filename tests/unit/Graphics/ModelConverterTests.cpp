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
#include "framework/Graphics/ModelConversion/OModelConverter.hpp"
#include "support/ModelFiles.hpp"
#include "support/ObjectContract.hpp"
#include "support/TemporaryDirectory.hpp"

using namespace anka::Graphics::ModelConversion;
using anka::Graphics::Model::Model;
using anka::Graphics::Model::ModelNode;
using anka::Graphics::Model::OModelFileReader;
using ayzit::Tests::readBytes;
namespace ModelFiles = ayzit::Tests::ModelFiles;

namespace
{
   // Converts real files and reads the result back with the viewer's own reader.
   class ModelConverterTest : public testing::Test
   {
      protected:
         ModelConversionResult convert(const std::wstring& source, const std::wstring& format, bool embed = true) const
         {
            return m_converter.convert({source, m_directory.file(L"out"), L"result", format, embed});
         }

         Model reread(const ModelConversionResult& result) const { return OModelFileReader::getInstance().read(result.outputPath); }

         std::wstring quad(const std::string& texture = {}) const
         {
            m_directory.write(L"model.mtl", ModelFiles::quadMtl(texture));
            return m_directory.write(L"model.obj", ModelFiles::quadObj());
         }

         std::wstring animated(void) const { return m_directory.write(L"model.gltf", ModelFiles::animatedGltf()); }

         void SetUp() override { std::filesystem::create_directories(m_directory.file(L"out")); }

         ayzit::Tests::TemporaryDirectory m_directory;
         const OModelConverter&           m_converter {OModelConverter::getInstance()};
   };

   // World translation of a named node, 'seconds' into the first clip.
   DirectX::XMFLOAT3 nodeAt(const Model& model, const std::wstring& name, double seconds)
   {
      using namespace anka::Graphics::Animation;
      SkeletonPose pose;
      OAnimationSampler {}.pose(buildSkeleton(model), 0, seconds, pose);
      for (std::size_t i {0}; i < model.nodes.size(); ++i)
         if (model.nodes[i].name == name)
            return {pose.nodeGlobals[i]._41, pose.nodeGlobals[i]._42, pose.nodeGlobals[i]._43};
      return {std::nanf(""), 0, 0};
   }
}

TEST_F(ModelConverterTest, HonoursTheObjectContract)
{
   EXPECT_EQ(L"ModelConverterObject", m_converter.getName());
   ayzit::Tests::expectObjectContract(OModelConverter::getInstance());
}

// ---------------------------------------------------------------------------------------
// Offered formats
// ---------------------------------------------------------------------------------------

TEST_F(ModelConverterTest, OffersCompleteAndUniqueFormats)
{
   std::set<std::wstring> ids;
   for (const WritableModelFormat& format : m_converter.writableFormats()) {
      EXPECT_FALSE(format.formatId.empty());
      EXPECT_FALSE(format.extension.empty());
      EXPECT_NE(L'.', format.extension.front());
      EXPECT_NE(std::wstring::npos, format.label.find(L"(." + format.extension + L")"));
      EXPECT_TRUE(ids.insert(format.formatId).second) << format.formatId;
   }

   for (const wchar_t* id : {L"fbx", L"fbxa", L"glb2", L"gltf2", L"collada", L"obj", L"stl", L"3ds", L"3mf", L"x", L"ply"})
      EXPECT_TRUE(ids.contains(id)) << id;
}

// Assimp's glTF 1 writers damage the file or crash the process.
TEST_F(ModelConverterTest, NeverOffersTheBrokenWriters)
{
   for (const WritableModelFormat& format : m_converter.writableFormats())
      EXPECT_TRUE(format.formatId != L"gltf" && format.formatId != L"glb");

   EXPECT_FALSE(convert(quad(), L"glb").success);
}

TEST_F(ModelConverterTest, KnowsWhichFormatsCarryAnimation)
{
   std::set<std::wstring> animated;
   for (const WritableModelFormat& format : m_converter.writableFormats())
      if (format.carriesAnimations)
         animated.insert(format.formatId);

   EXPECT_EQ((std::set<std::wstring> {L"assbin", L"assjson", L"assxml", L"collada", L"fbx", L"fbxa", L"glb2", L"gltf2"}), animated);
}

TEST_F(ModelConverterTest, KnowsWhichFormatsEmbedTextures)
{
   std::set<std::wstring> always;
   std::set<std::wstring> optional;
   for (const WritableModelFormat& format : m_converter.writableFormats()) {
      if (format.textureEmbedding == TextureEmbedding::Always)
         always.insert(format.formatId);
      if (format.textureEmbedding == TextureEmbedding::Optional)
         optional.insert(format.formatId);
   }

   EXPECT_EQ((std::set<std::wstring> {L"glb2"}), always);
   EXPECT_EQ((std::set<std::wstring> {L"fbx", L"fbxa", L"gltf2"}), optional);
}

// ---------------------------------------------------------------------------------------
// Requests
// ---------------------------------------------------------------------------------------

TEST_F(ModelConverterTest, IncompleteOrImpossibleRequestsFail)
{
   const std::wstring source {quad()};
   const std::wstring out {m_directory.file(L"out")};
   for (const ModelConversionRequest& request : std::vector<ModelConversionRequest> {
           {}, {L"", out, L"r", L"obj"}, {source, L"", L"r", L"obj"}, {source, out, L"", L"obj"}, {source, out, L"r", L""},
           {source, out, L"r", L"nonsense"}, {m_directory.file(L"missing.obj"), out, L"r", L"obj"}, {source, m_directory.file(L"no\\such\\folder"), L"r", L"stl"}}) {
      const ModelConversionResult result {m_converter.convert(request)};
      EXPECT_FALSE(result.success);
      EXPECT_TRUE(result.outputPath.empty());
   }
}

TEST_F(ModelConverterTest, TheOutputNameIsUsedLiterally)
{
   const ModelConversionResult result {m_converter.convert({quad(), m_directory.file(L"out"), L"v1.2 \u015Fekil", L"stl"})};

   ASSERT_TRUE(result.success);
   EXPECT_EQ(m_directory.file(L"out\\v1.2 \u015Fekil.stl"), result.outputPath);
   EXPECT_TRUE(std::filesystem::exists(result.outputPath));
}

// Same folder, name and format as the source, in whatever spelling: the original survives.
TEST_F(ModelConverterTest, TheSourceIsNeverOverwritten)
{
   const std::wstring source {quad()};
   const std::string  before {readBytes(source)};
   for (const std::wstring& folder : {m_directory.path().wstring(), m_directory.file(L"out\\.."), m_directory.path().wstring() + L"\\"}) {
      const ModelConversionResult result {m_converter.convert({source, folder, L"MODEL", L"obj"})};
      ASSERT_TRUE(result.success);
      EXPECT_EQ(L"MODEL_converted.obj", std::filesystem::path {result.outputPath}.filename().wstring());
      EXPECT_EQ(before, readBytes(source));
   }
}

// ---------------------------------------------------------------------------------------
// Geometry in every format the viewer can read back
// ---------------------------------------------------------------------------------------

class GeometryRoundTripTest : public ModelConverterTest, public testing::WithParamInterface<const wchar_t*> {};

TEST_P(GeometryRoundTripTest, KeepsTrianglesAndProportions)
{
   const ModelConversionResult result {convert(quad(), GetParam())};
   ASSERT_TRUE(result.success);
   const Model model {reread(result)};

   EXPECT_EQ(2u, model.totalTriangles());
   std::array<float, 3> size {model.bounds.size().x, model.bounds.size().y, model.bounds.size().z};
   std::sort(size.begin(), size.end());
   EXPECT_NEAR(0.0f, size[0], 1e-3f);
   EXPECT_NEAR(2.0f, size[2] / size[1], 1e-3f);   // the unit may differ, the shape may not
}

// Both parts of an instanced scene have to stay at their places.
TEST_P(GeometryRoundTripTest, KeepsEveryInstance)
{
   const std::wstring          source {m_directory.write(L"instances.gltf", ModelFiles::instancedGltf())};
   const ModelConversionResult result {convert(source, GetParam())};
   ASSERT_TRUE(result.success);
   const Model model {reread(result)};
   const auto  size = model.bounds.size();

   EXPECT_NEAR(11.0f, (std::max)({size.x, size.y, size.z}) / (std::min)((std::max)(size.x, size.y), (std::max)(size.y, size.z)), 0.01f);
}

INSTANTIATE_TEST_CASE_P(Formats, GeometryRoundTripTest, testing::Values(
   L"fbx", L"fbxa", L"glb2", L"gltf2", L"collada", L"obj", L"objnomtl", L"stl", L"stlb", L"ply", L"plyb", L"3ds", L"3mf", L"x", L"assbin"), );

// ---------------------------------------------------------------------------------------
// Animation
// ---------------------------------------------------------------------------------------

class AnimationRoundTripTest : public ModelConverterTest, public testing::WithParamInterface<const wchar_t*> {};

// Unaligned tracks, tick rates and Euler branches all show up here as a wrong pose or length.
TEST_P(AnimationRoundTripTest, KeepsTimingAndMotion)
{
   const ModelConversionResult result {convert(animated(), GetParam())};
   ASSERT_TRUE(result.success);
   const Model model {reread(result)};
   ASSERT_EQ(1u, model.animations.size());

   EXPECT_NEAR(2'000.0, static_cast<double>(model.animations[0].duration.count()), 45.0);
   const float start {nodeAt(model, L"Hip", 0.0).x};
   const float unit {nodeAt(model, L"Hip", 1.0).x - start};   // centimetres or metres
   EXPECT_GT(std::abs(unit), 0.0f);
   EXPECT_NEAR(0.5f, (nodeAt(model, L"Hip", 0.5).x - start) / unit, 0.02f);
   EXPECT_NEAR(1.5f, (nodeAt(model, L"Hip", 1.5).x - start) / unit, 0.02f);
}

INSTANTIATE_TEST_CASE_P(Formats, AnimationRoundTripTest, testing::Values(L"fbx", L"fbxa", L"glb2", L"gltf2", L"collada", L"assbin"), );

// The converted clip lasts as long as the original even when the source states no rate.
TEST_F(ModelConverterTest, AClipWithoutARateKeepsItsSpeed)
{
   const std::wstring source {m_directory.write(L"model.x", ModelFiles::animatedX(0))};
   for (const wchar_t* format : {L"fbx", L"glb2", L"collada"}) {
      const Model model {reread(convert(source, format))};
      ASSERT_EQ(1u, model.animations.size()) << format;
      EXPECT_NEAR(2'000.0, static_cast<double>(model.animations[0].duration.count()), 1.0) << format;
   }
}

// ---------------------------------------------------------------------------------------
// Textures
// ---------------------------------------------------------------------------------------

struct TextureTravelCase
{
   const wchar_t* format;
   bool           embed;
   bool           fileExpected;
};

class TextureTravelTest : public ModelConverterTest, public testing::WithParamInterface<TextureTravelCase> {};

TEST_P(TextureTravelTest, TheConvertedModelIsStillTextured)
{
   m_directory.write(L"skin.bmp", ModelFiles::solidBmp(8, 4, 255, 0, 0));
   const std::wstring          source {quad("skin.bmp")};
   const ModelConversionResult result {convert(source, GetParam().format, GetParam().embed)};
   std::filesystem::remove(m_directory.file(L"skin.bmp"));   // must not be needed any more
   ASSERT_TRUE(result.success);

   EXPECT_EQ(GetParam().fileExpected, std::filesystem::exists(m_directory.file(L"out\\skin.bmp")));
   const Model model {reread(result)};
   ASSERT_EQ(1u, model.textures.size());
   EXPECT_EQ(8u, model.textures[0].width());
}

INSTANTIATE_TEST_CASE_P(Formats, TextureTravelTest, testing::Values(
   TextureTravelCase {L"fbx", true, false}, TextureTravelCase {L"fbx", false, true}, TextureTravelCase {L"glb2", true, false},
   TextureTravelCase {L"glb2", false, false},   // a GLB is one file, whatever was asked for
   TextureTravelCase {L"fbxa", true, false}, TextureTravelCase {L"fbxa", false, true},
   TextureTravelCase {L"gltf2", true, false}, TextureTravelCase {L"gltf2", false, true}, TextureTravelCase {L"obj", true, true}, TextureTravelCase {L"collada", true, true}), );

TEST_F(ModelConverterTest, ImagesInsideTheSourceBecomeFilesForPlainFormats)
{
   const ModelConversionResult result {convert(animated(), L"obj")};
   ASSERT_TRUE(result.success);
   const Model model {reread(result)};

   ASSERT_EQ(1u, model.textures.size());
   EXPECT_EQ(4u, model.textures[0].width());
}

// "Do not embed" also holds for images that came embedded: they leave the file.
TEST_F(ModelConverterTest, ImagesInsideTheSourceBecomeFilesWhenEmbeddingIsOff)
{
   for (const wchar_t* format : {L"fbx", L"fbxa", L"gltf2"}) {
      const Model embedded {reread(convert(animated(), format, true))};
      EXPECT_EQ(1u, embedded.textures.size()) << format;
      EXPECT_FALSE(std::filesystem::exists(m_directory.file(L"out\\texture0.bmp"))) << format;

      const Model external {reread(convert(animated(), format, false))};
      EXPECT_EQ(1u, external.textures.size()) << format;
      EXPECT_TRUE(std::filesystem::remove(m_directory.file(L"out\\texture0.bmp"))) << format;
   }
}

// Every format on offer must at least write something without crashing, dump formats included.
TEST_F(ModelConverterTest, EveryOfferedFormatWritesTheAnimatedModel)
{
   const std::wstring source {animated()};
   for (const WritableModelFormat& format : m_converter.writableFormats()) {
      const ModelConversionResult result {m_converter.convert({source, m_directory.file(L"out"), format.formatId, format.formatId})};
      EXPECT_TRUE(result.success) << format.formatId;
      EXPECT_FALSE(readBytes(result.outputPath).empty()) << format.formatId;
   }
}
