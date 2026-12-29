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

#include "framework/Graphics/Model/ModelInfoText.hpp"

using namespace DirectX;
using namespace anka::Graphics::Model;

namespace
{
   // A model with the given number of vertices and indices per mesh.
   Model modelOf(std::initializer_list<std::pair<std::size_t, std::size_t>> meshes)
   {
      Model model;
      for (const auto& [vertices, indices] : meshes) {
         Mesh mesh;
         mesh.vertices.resize(vertices);
         mesh.indices.resize(indices);
         model.meshes.push_back(std::move(mesh));
      }
      return model;
   }

   BoundingBox boxOf(XMFLOAT3 a, XMFLOAT3 b)
   {
      BoundingBox box;
      box.expand(a);
      box.expand(b);
      return box;
   }

   Material materialWith(TextureSlot slot, int texture)
   {
      Material material;
      material.textures[static_cast<std::size_t>(slot)] = texture;
      return material;
   }

   const std::wstring k_dash {L"\u2014"};
}

// ---------------------------------------------------------------------------------------
// Bounding box
// ---------------------------------------------------------------------------------------

TEST(BoundingBoxTest, StartsEmpty)
{
   const BoundingBox box;

   EXPECT_FALSE(box.valid());
   EXPECT_EQ(0.0f, box.size().x);
   EXPECT_EQ(0.0f, box.diagonal());
}

TEST(BoundingBoxTest, OnePointIsAValidBoxWithoutExtent)
{
   BoundingBox box;
   box.expand({1, 2, 3});

   EXPECT_TRUE(box.valid());
   EXPECT_EQ(2.0f, box.center().y);
   EXPECT_EQ(0.0f, box.diagonal());
}

TEST(BoundingBoxTest, GrowsInEveryDirection)
{
   const BoundingBox box {boxOf({-1, 5, 0}, {3, -5, 2})};

   EXPECT_EQ(-1.0f, box.min.x);
   EXPECT_EQ(-5.0f, box.min.y);
   EXPECT_EQ(4.0f, box.size().x);
   EXPECT_EQ(10.0f, box.size().y);
   EXPECT_EQ(1.0f, box.center().x);
   EXPECT_FLOAT_EQ(std::sqrt(16.0f + 100.0f + 4.0f), box.diagonal());
}

TEST(BoundingBoxTest, MergingAnEmptyBoxChangesNothing)
{
   BoundingBox box {boxOf({0, 0, 0}, {1, 1, 1})};
   box.merge(BoundingBox {});
   EXPECT_EQ(1.0f, box.max.x);

   BoundingBox empty;
   empty.merge(BoundingBox {});
   EXPECT_FALSE(empty.valid());
   empty.merge(box);
   EXPECT_EQ(1.0f, empty.size().z);
}

// ---------------------------------------------------------------------------------------
// Model value types
// ---------------------------------------------------------------------------------------

TEST(ModelTest, EmptinessAndTotals)
{
   EXPECT_TRUE(Model {}.empty());
   EXPECT_EQ(0u, Model {}.totalVertices());

   const Model model {modelOf({{4, 6}, {3, 3}, {0, 0}})};
   EXPECT_FALSE(model.empty());
   EXPECT_EQ(7u, model.totalVertices());
   EXPECT_EQ(3u, model.totalTriangles());
}

TEST(ModelTest, AnimationNeedsBonesAndClips)
{
   Model model;
   EXPECT_FALSE(model.animated());
   model.animations.emplace_back();
   EXPECT_FALSE(model.animated());
   model.bones.emplace_back();
   EXPECT_TRUE(model.animated());
}

TEST(MaterialTest, DefaultsToAPlainWhiteDielectric)
{
   const Material material;

   EXPECT_EQ(1.0f, material.baseColor.x);
   EXPECT_EQ(0.0f, material.emissive.x);
   EXPECT_EQ(0.0f, material.metallic);
   EXPECT_EQ(1.0f, material.roughness);
   EXPECT_EQ(1.0f, material.opacity);
   EXPECT_FALSE(material.doubleSided);
   for (std::size_t slot {0}; slot < static_cast<std::size_t>(TextureSlot::Count); ++slot)
      EXPECT_FALSE(material.hasTexture(static_cast<TextureSlot>(slot)));
}

TEST(MaterialTest, TextureZeroCountsAsATexture)
{
   const Material material {materialWith(TextureSlot::Normal, 0)};

   EXPECT_TRUE(material.hasTexture(TextureSlot::Normal));
   EXPECT_FALSE(material.hasTexture(TextureSlot::BaseColor));
}

TEST(ModelNodeTest, DefaultsToAnIdentityRoot)
{
   const ModelNode node;

   EXPECT_TRUE(XMMatrixIsIdentity(XMLoadFloat4x4(&node.localTransform)));
   EXPECT_EQ(ModelNode::k_noParent, node.parent);
   EXPECT_EQ(ModelBone::k_noNode, ModelBone {}.node);
   EXPECT_TRUE(ModelAnimationClip {}.empty());
}

// ---------------------------------------------------------------------------------------
// Info text
// ---------------------------------------------------------------------------------------

struct GroupCase
{
   std::size_t  vertices;
   std::wstring text;
};

class DigitGroupingTest : public testing::TestWithParam<GroupCase> {};

TEST_P(DigitGroupingTest, SeparatesThousands)
{
   EXPECT_EQ(GetParam().text, ModelInfoText::vertices(modelOf({{GetParam().vertices, 0}})));
}

INSTANTIATE_TEST_CASE_P(Counts, DigitGroupingTest, testing::Values(
   GroupCase {0, L"0"}, GroupCase {7, L"7"}, GroupCase {999, L"999"}, GroupCase {1'000, L"1,000"},
   GroupCase {12'345, L"12,345"}, GroupCase {999'999, L"999,999"}, GroupCase {1'000'000, L"1,000,000"}), );

TEST(ModelInfoTextTest, CountsTheGeometry)
{
   const Model model {modelOf({{4, 6}, {3, 3}})};

   EXPECT_EQ(L"2", ModelInfoText::meshes(model));
   EXPECT_EQ(L"3", ModelInfoText::triangles(model));
}

TEST(ModelInfoTextTest, CountsEveryOtherPart)
{
   Model model;
   model.materials.resize(3);
   model.textures.resize(4);
   model.bones.resize(5);
   model.animations.resize(6);

   EXPECT_EQ(L"3", ModelInfoText::materials(model));
   EXPECT_EQ(L"4", ModelInfoText::textures(model));
   EXPECT_EQ(L"5", ModelInfoText::bones(model));
   EXPECT_EQ(L"6", ModelInfoText::animations(model));
}

TEST(ModelInfoTextTest, SlotCountsAreDistinctTextures)
{
   Model model;
   model.materials = {materialWith(TextureSlot::BaseColor, 0), materialWith(TextureSlot::BaseColor, 0), materialWith(TextureSlot::BaseColor, 2), materialWith(TextureSlot::Normal, 1)};

   EXPECT_EQ(2u, ModelInfoText::slotTextureCount(model, TextureSlot::BaseColor));
   EXPECT_EQ(1u, ModelInfoText::slotTextureCount(model, TextureSlot::Normal));
   EXPECT_EQ(0u, ModelInfoText::slotTextureCount(model, TextureSlot::Height));
}

TEST(ModelInfoTextTest, DimensionsHaveTwoDecimals)
{
   Model model;
   EXPECT_EQ(k_dash, ModelInfoText::dimensions(model));
   model.bounds = boxOf({0, 0, 0}, {1.005f, 20.0f, 1234.567f});
   EXPECT_EQ(L"1.00 \u00D7 20.00 \u00D7 1234.57", ModelInfoText::dimensions(model));
}

TEST(ModelInfoTextTest, TheFormatFallsBackToADash)
{
   Model model;
   EXPECT_EQ(k_dash, ModelInfoText::format(model));
   model.formatName = L"FBX";
   EXPECT_EQ(L"FBX", ModelInfoText::format(model));
}

TEST(ModelInfoTextTest, TheSummaryListsEveryRow)
{
   Model model {modelOf({{4, 6}})};
   model.formatName = L"OBJ";
   model.bounds     = boxOf({0, 0, 0}, {1, 2, 3});

   EXPECT_EQ(L"Format: OBJ\nMeshes: 1\nTriangles: 2\nVertices: 4\nMaterials: 0\nTextures: 0\nBones: 0\nAnimations: 0\nSize: 1.00 \u00D7 2.00 \u00D7 3.00", ModelInfoText::summary(model));
}
