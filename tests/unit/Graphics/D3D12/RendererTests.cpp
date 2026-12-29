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

#include "framework/Graphics/Camera/OOrbitCamera.hpp"
#include "framework/Graphics/Model/OModelFileReader.hpp"
#include "framework/Graphics/Renderer/LightSet.hpp"
#include "framework/Graphics/Renderer/O3DRenderer.hpp"
#include "support/GpuSession.hpp"
#include "support/ModelFiles.hpp"
#include "support/ObjectContract.hpp"
#include "support/TemporaryDirectory.hpp"
#include "support/win32/FakeProcess.hpp"

using namespace anka::Graphics;
using namespace anka::Graphics::Renderer;
using namespace ayzit::Tests;
using anka::Graphics::D3D12::OD3D12Context;
using anka::Graphics::Model::OModelFileReader;
using ModelData = anka::Graphics::Model::Model;

namespace
{
   constexpr std::uint32_t k_size {128};

   // The whole pipeline, from a model to pixels. Pictures are compared with each other and
   // never with stored files, so the tests hold on every graphics card.
   class RendererTest : public testing::Test
   {
      protected:
         static ModelData load(const wchar_t* name, const std::string& content)
         {
            const TemporaryDirectory directory;
            directory.write(L"model.mtl", ModelFiles::quadMtl());
            return OModelFileReader::getInstance().read(directory.write(name, content));
         }

         static ModelData quad(void) { return load(L"model.obj", ModelFiles::quadObj()); }

         void TearDown() override { EXPECT_EQ("", validationErrors(OD3D12Context::getInstance().device())); }

         static DirectX::XMFLOAT4X4 viewProjectionOf(const Camera::OOrbitCamera& camera)
         {
            DirectX::XMFLOAT4X4 matrix;
            XMStoreFloat4x4(&matrix, XMMatrixMultiply(camera.view(), camera.projection()));

            return matrix;
         }

         // The camera's own light, straight from the eye along the line of sight.
         static void addCamera(RenderView& view, const Camera::OOrbitCamera& camera, float radius)
         {
            const auto [x, y, z] = camera.position();
            const auto [dx, dy, dz] = camera.forward();
            view.viewProj          = viewProjectionOf(camera);
            view.cameraPos         = {x, y, z, 1.0f};
            view.spotPos           = view.cameraPos;
            view.cameraSpotDir     = {dx, dy, dz, 0.0f};
            view.cameraSpotRefDist = radius * 3.4f;
            view.cameraSpotRange   = radius * 8.0f;
         }

         // The front view of 'model' the way the application sets it up, without sky and grid.
         static RenderView viewOf(const ModelData& model)
         {
            Camera::OOrbitCamera camera;
            camera.setViewport(k_size, k_size);
            const float radius {(std::max)(model.bounds.diagonal() * 0.5f, 0.001f)};
            camera.frame(model.bounds.center(), radius);
            camera.setStandardView(Camera::StandardView::Back);
            RenderView view {.viewportWidth = k_size, .viewportHeight = k_size, .showGrid = false, .showSkybox = false};
            addCamera(view, camera, radius);
            view.groundY   = model.bounds.min.y;
            view.gridScale = radius;

            return view;
         }

         static RenderView emptyView(void) { return viewOf(quad()); }

         // Seen from above, because from the side the floor is just a line.
         static RenderView floorView(void)
         {
            Camera::OOrbitCamera camera;
            camera.setViewport(k_size, k_size);
            camera.frame({0, 0, 0}, 1.0f);
            RenderView view {emptyView()};
            view.viewProj = viewProjectionOf(camera);

            return view;
         }

         // How many pixels of the columns [from, to) the model covers.
         static std::size_t coverage(const Picture& picture, const Picture& empty, std::uint32_t from, std::uint32_t to)
         {
            std::size_t count {0};
            for (std::uint32_t y {0}; y < k_size; ++y)
               for (std::uint32_t x {from}; x < to; ++x)
                  count += picture.at(x, y) == empty.at(x, y) ? 0 : 1;

            return count;
         }

         // The middle pixel of 'model' in a shading mode.
         Pixel centerOf(const ModelData& model, std::uint32_t shadingMode)
         {
            RenderView view {viewOf(model)};
            view.shadingMode = shadingMode;

            return m_offscreen.render(view).at(k_size / 2, k_size / 2);
         }

         OffscreenRenderer m_offscreen {k_size, k_size};
         O3DRenderer&      m_renderer {O3DRenderer::getInstance()};
   };
}

TEST(RenderViewTest, TheDefaultsLightAnEmptyScene)
{
   const RenderView view;
   const LightSet   lights;

   EXPECT_TRUE(view.showGrid);
   EXPECT_TRUE(view.showSkybox);
   EXPECT_EQ(0u, view.shadingMode);
   EXPECT_EQ(0u, view.fillMode);
   EXPECT_LT(lights.spotInnerAngle, lights.spotOuterAngle);
   const auto& sun = k_sunDirection;
   EXPECT_NEAR(1.0f, std::sqrt(sun.x * sun.x + sun.y * sun.y + sun.z * sun.z), 0.01f);
}

TEST_F(RendererTest, HonoursTheObjectContract)
{
   expectObjectContract(m_renderer);
   EXPECT_TRUE(m_renderer.initialize());
}

// ---------------------------------------------------------------------------------------
// Models
// ---------------------------------------------------------------------------------------

TEST_F(RendererTest, AnEmptySceneIsUniform)
{
   const Picture picture {m_offscreen.render(emptyView())};
   for (const auto [x, y] : {std::pair {0u, 0u}, std::pair {64u, 64u}, std::pair {127u, 127u}})
      EXPECT_EQ(picture.at(5, 90), picture.at(x, y));

   EXPECT_EQ(255, picture.at(0, 0).alpha);
}

TEST_F(RendererTest, AModelAppearsWhereItStands)
{
   const ModelData model {quad()};
   const Picture   empty {m_offscreen.render(viewOf(model))};
   ASSERT_TRUE(m_renderer.setModel(model));
   const Picture picture {m_offscreen.render(viewOf(model))};

   EXPECT_GT(picture.differences(empty), 2'000u);
   EXPECT_NE(empty.at(64, 64), picture.at(64, 64));
   EXPECT_GT(picture.at(64, 64).red, picture.at(64, 64).blue + 40);   // the material is red
   EXPECT_LE(std::abs(picture.at(2, 2).red - empty.at(2, 2).red), 40);
}

TEST_F(RendererTest, ClearingRemovesTheModel)
{
   const ModelData model {quad()};
   const Picture   empty {m_offscreen.render(viewOf(model))};
   m_renderer.setModel(model);
   m_renderer.clearModel();

   EXPECT_EQ(0u, m_offscreen.render(viewOf(model)).differences(empty));
}

TEST_F(RendererTest, ReplacingAModelLeavesNothingBehind)
{
   const ModelData instances {load(L"i.gltf", ModelFiles::instancedGltf())};
   m_renderer.setModel(instances);
   const Picture direct {m_offscreen.render(viewOf(instances))};
   m_renderer.setModel(quad());
   m_offscreen.render(viewOf(instances));
   m_renderer.setModel(instances);

   EXPECT_LT(m_offscreen.render(viewOf(instances)).differences(direct), 5u);
}

TEST_F(RendererTest, EveryInstanceIsDrawn)
{
   const ModelData model {load(L"i.gltf", ModelFiles::instancedGltf())};
   const Picture   empty {m_offscreen.render(viewOf(model))};
   m_renderer.setModel(model);
   const Picture picture {m_offscreen.render(viewOf(model))};

   EXPECT_GT(coverage(picture, empty, 0, k_size / 2), 10u);
   EXPECT_GT(coverage(picture, empty, k_size / 2, k_size), 10u);
}

TEST_F(RendererTest, AnEmptyModelIsHarmless)
{
   m_renderer.setModel(ModelData {});

   EXPECT_NO_THROW(m_offscreen.render(emptyView()));
}

// Bad files name materials, textures and bones that do not exist.
TEST_F(RendererTest, DanglingIndicesDoNotCrash)
{
   ModelData model {quad()};
   model.meshes[0].materialIndex = 99;
   m_renderer.setModel(model);
   EXPECT_NO_THROW(m_offscreen.render(viewOf(model)));

   model.meshes[0].materialIndex = 0;
   for (auto& slot : model.materials[0].textures)
      slot = 42;
   m_renderer.setModel(model);
   EXPECT_NO_THROW(m_offscreen.render(viewOf(model)));
}

// ---------------------------------------------------------------------------------------
// View options
// ---------------------------------------------------------------------------------------

TEST_F(RendererTest, TheSkyCanBeSwitched)
{
   const RenderView plain {emptyView()};
   const Picture    base {m_offscreen.render(plain)};
   RenderView       sky {plain};
   sky.showSkybox = true;

   EXPECT_GT(m_offscreen.render(sky).differences(base), k_size * k_size / 2u);
   EXPECT_EQ(0u, m_offscreen.render(plain).differences(base));
}

TEST_F(RendererTest, TheGridCanBeSwitched)
{
   const RenderView plain {floorView()};
   const Picture    base {m_offscreen.render(plain)};
   RenderView       grid {plain};
   grid.showGrid = true;

   EXPECT_GT(m_offscreen.render(grid).differences(base), 100u);
   EXPECT_EQ(0u, m_offscreen.render(plain).differences(base));
}

TEST_F(RendererTest, FillModesCoverLessAndLess)
{
   const ModelData model {quad()};
   RenderView      view {viewOf(model)};
   const Picture   empty {m_offscreen.render(view)};
   m_renderer.setModel(model);
   std::size_t previous {k_size * k_size};
   for (const std::uint32_t mode : {0u, 1u, 2u}) {   // solid, wireframe, points
      view.fillMode = mode;
      const std::size_t covered {m_offscreen.render(view).differences(empty, 20)};
      EXPECT_TRUE(0 < covered && covered < previous) << "mode " << mode << " covers " << covered;
      previous = covered;
   }
}

TEST_F(RendererTest, ShadingModesDiffer)
{
   const ModelData model {quad()};
   m_renderer.setModel(model);
   const Pixel lit {centerOf(model, 0)};
   const Pixel unlit {centerOf(model, 1)};
   const Pixel lightingOnly {centerOf(model, 2)};

   EXPECT_NE(lit, unlit);
   EXPECT_GT(unlit.red, unlit.green + 100);                        // the plain material color
   EXPECT_LT(std::abs(lightingOnly.red - lightingOnly.green), 60);   // the material is gone
}

TEST_F(RendererTest, EveryFrameSlotDrawsTheSame)
{
   const ModelData model {quad()};
   m_renderer.setModel(model);
   const Picture first {m_offscreen.render(viewOf(model), 0)};
   for (const std::uint32_t slot : {1u, 2u, 0u})
      EXPECT_LT(m_offscreen.render(viewOf(model), slot).differences(first), 5u) << slot;
}

// ---------------------------------------------------------------------------------------
// Animation
// ---------------------------------------------------------------------------------------

TEST_F(RendererTest, AnimationMovesTheSkin)
{
   const ModelData  model {load(L"a.gltf", ModelFiles::animatedGltf())};
   const RenderView view {viewOf(model)};
   ASSERT_TRUE(m_renderer.setModel(model));
   m_renderer.updateAnimation(0, 0.0);
   const Picture start {m_offscreen.render(view)};
   m_renderer.updateAnimation(0, 0.5);
   EXPECT_GT(m_offscreen.render(view).differences(start), 100u);

   m_renderer.updateAnimation(-1, 0.5);  // no clip: the bind pose, equal to the first key here
   EXPECT_LT(m_offscreen.render(view).differences(start), 5u);
}

TEST_F(RendererTest, AnimationsLoop)
{
   const ModelData  model {load(L"a.gltf", ModelFiles::animatedGltf())};
   const RenderView view {viewOf(model)};
   m_renderer.setModel(model);
   m_renderer.updateAnimation(0, 0.0);
   const Picture start {m_offscreen.render(view)};
   m_renderer.updateAnimation(0, 2.0);   // one full loop later

   EXPECT_LT(m_offscreen.render(view).differences(start), 5u);
}

TEST_F(RendererTest, UnknownClipsAndStaticModelsAreHarmless)
{
   m_renderer.updateAnimation(0, 1.0);
   m_renderer.setModel(quad());
   const Picture before {m_offscreen.render(emptyView())};
   m_renderer.updateAnimation(7, 1.0);

   EXPECT_LT(m_offscreen.render(emptyView()).differences(before), 5u);
}

// ---------------------------------------------------------------------------------------
// Life cycle
// ---------------------------------------------------------------------------------------

TEST_F(RendererTest, ResizingKeepsTheModel)
{
   const ModelData model {quad()};
   m_renderer.setModel(model);
   const Picture before {m_offscreen.render(viewOf(model))};
   m_offscreen.resize(200, 60);
   EXPECT_EQ(200u * 60u, m_offscreen.render(viewOf(model)).size());
   m_offscreen.resize(1, 1);
   EXPECT_EQ(1u, m_offscreen.render(viewOf(model)).size());
   m_offscreen.resize(k_size, k_size);

   EXPECT_LT(m_offscreen.render(viewOf(model)).differences(before), 5u);
}

TEST_F(RendererTest, ZeroSizesAreRefused)
{
   EXPECT_FALSE(m_renderer.resize(0, 10));
   EXPECT_FALSE(m_renderer.resize(10, 0));
   EXPECT_NO_THROW(m_offscreen.render(emptyView()));
}

TEST_F(RendererTest, RestartsAfterALostDevice)
{
   const ModelData model {quad()};
   m_renderer.setModel(model);
   const Picture before {m_offscreen.render(viewOf(model))};
   OD3D12Context::getInstance().waitForGpu();
   m_renderer.deinitialize();
   EXPECT_FALSE(m_renderer.setModel(model));
   EXPECT_NO_THROW(m_renderer.recordScene(viewOf(model), {}));
   m_offscreen.resize(k_size, k_size);
   ASSERT_TRUE(m_renderer.setModel(model));

   EXPECT_LT(m_offscreen.render(viewOf(model)).differences(before), 5u);
}

// ---------------------------------------------------------------------------------------
// Skybox
// ---------------------------------------------------------------------------------------

namespace
{
   // A "Skybox" folder beside a pretended executable, one plain color per face.
   class SkyboxTest : public testing::Test
   {
      protected:
         void SetUp() override
         {
            const std::pair<const wchar_t*, Pixel> faces[] {{L"right", {0, 0, 255}}, {L"left", {0, 255, 0}}, {L"top", {255, 0, 0}},
                                                            {L"bottom", {0, 255, 255}}, {L"front", {255, 0, 255}}, {L"back", {255, 255, 0}}};
            for (const auto& [name, color] : faces)
               m_directory.write(std::wstring {L"Skybox\\"} + name + L".jpg", ModelFiles::solidBmp(8, 8, color.red, color.green, color.blue));
            FakeProcess::instance().modulePath = m_directory.file(L"Ayzit.exe");
         }

         void TearDown() override { FakeProcess::reset(); }

         // The color in the middle of the screen when looking along 'direction'.
         static Pixel look(OffscreenRenderer& renderer, const DirectX::XMFLOAT3& direction)
         {
            const DirectX::XMVECTOR up {std::abs(direction.y) > 0.5f ? DirectX::XMVectorSet(0, 0, 1, 0) : DirectX::XMVectorSet(0, 1, 0, 0)};
            RenderView view;
            view.showGrid = false;
            XMStoreFloat4x4(&view.viewProj, XMMatrixMultiply(DirectX::XMMatrixLookToLH(DirectX::XMVectorZero(), XMLoadFloat3(&direction), up),
                                                             DirectX::XMMatrixPerspectiveFovLH(0.8f, 1.0f, 0.1f, 100.0f)));
            return renderer.render(view).at(32, 32);
         }

         TemporaryDirectory m_directory;
   };

   bool bright(std::uint8_t channel) { return channel > 128; }

   // Which channels are lit, as "RGB" letters; tone mapping changes values, not this.
   std::string hue(const Pixel& pixel)
   {
      return std::string {bright(pixel.red) ? "R" : ""} + (bright(pixel.green) ? "G" : "") + (bright(pixel.blue) ? "B" : "");
   }
}

TEST_F(SkyboxTest, EachFaceLiesInItsDirection)
{
   OffscreenRenderer renderer {64, 64};

   EXPECT_EQ("R", hue(look(renderer, {1, 0, 0})));
   EXPECT_EQ("G", hue(look(renderer, {-1, 0, 0})));
   EXPECT_EQ("B", hue(look(renderer, {0, 1, 0})));
   EXPECT_EQ("RG", hue(look(renderer, {0, -1, 0})));
   EXPECT_EQ("RB", hue(look(renderer, {0, 0, 1})));
   EXPECT_EQ("GB", hue(look(renderer, {0, 0, -1})));
}

// One missing face: the computed sky takes over as a whole instead of a cube with a hole.
TEST_F(SkyboxTest, AMissingFaceFallsBackToTheComputedSky)
{
   std::filesystem::remove(m_directory.file(L"Skybox\\left.jpg"));
   OffscreenRenderer renderer {64, 64};

   EXPECT_NE("R", hue(look(renderer, {1, 0, 0})));
}
