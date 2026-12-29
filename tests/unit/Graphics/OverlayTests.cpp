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

#include "OAyzitHudSource.hpp"
#include "framework/Graphics/Overlay/OAxisGizmo.hpp"
#include "support/OffscreenCanvas.hpp"

#include <atomic>
#include <thread>

using namespace anka::Graphics::Overlay;
using namespace ayzit::Tests;
using ayzit::Viewport::OAyzitHudSource;
using DirectX::XMFLOAT4X4;

namespace
{
   constexpr float k_width {800.0f};

   bool operator==(const VpHit& a, const VpHit& b)
   {
      return a.header == b.header && a.item == b.item && a.insidePanel == b.insidePanel;
   }

   XMFLOAT4X4 viewMatrix(const DirectX::XMMATRIX& matrix)
   {
      XMFLOAT4X4 view;
      XMStoreFloat4x4(&view, matrix);
      return view;
   }
}

// ---------------------------------------------------------------------------------------
// Caption buttons
// ---------------------------------------------------------------------------------------

namespace
{
   struct CaptionCase
   {
      float         x;
      float         y;
      CaptionButton button;
   };
}

class CaptionHitTest : public testing::TestWithParam<CaptionCase> {};

// 30 x 28 buttons, 6 apart, 8 from the top and 10 from the right; right and bottom excluded.
TEST_P(CaptionHitTest, FindsTheButton)
{
   EXPECT_EQ(GetParam().button, OCaptionButtons {}.hitTest(GetParam().x, GetParam().y, k_width));
}

INSTANTIATE_TEST_CASE_P(Points, CaptionHitTest, testing::Values(
   CaptionCase {775, 20, CaptionButton::Close}, CaptionCase {760, 8, CaptionButton::Close}, CaptionCase {789.9f, 35.9f, CaptionButton::Close},
   CaptionCase {790, 20, CaptionButton::None}, CaptionCase {775, 36, CaptionButton::None}, CaptionCase {775, 7.9f, CaptionButton::None},
   CaptionCase {757, 20, CaptionButton::None}, CaptionCase {740, 20, CaptionButton::Maximize}, CaptionCase {700, 20, CaptionButton::Minimize},
   CaptionCase {687, 20, CaptionButton::None}, CaptionCase {-5, -5, CaptionButton::None}), );

TEST(CaptionButtonsTest, StayAtTheRightEdge)
{
   for (const float width : {200.0f, 1920.0f, 3840.0f})
      EXPECT_EQ(CaptionButton::Close, OCaptionButtons {}.hitTest(width - 20.0f, 20.0f, width));
}

namespace
{
   class CaptionDrawTest : public testing::Test
   {
      protected:
         const std::vector<Pixel>& draw(void)
         {
            return m_canvas.paint([this](auto* context, auto* dwrite) { m_buttons.draw(context, dwrite, 200.0f); });
         }

         static constexpr D2D1_RECT_F k_closeArea {160, 8, 190, 36};
         static constexpr D2D1_RECT_F k_minimizeArea {88, 8, 118, 36};

         OffscreenCanvas m_canvas {200, 60};
         OCaptionButtons m_buttons;
   };
}

TEST_F(CaptionDrawTest, AHoveredButtonGetsAPlate)
{
   draw();
   const int resting {m_canvas.inkIn(k_closeArea)};
   const int neighbour {m_canvas.inkIn(k_minimizeArea)};
   m_buttons.setHovered(CaptionButton::Close);
   draw();

   EXPECT_GT(m_canvas.inkIn(k_closeArea), resting + 300);
   EXPECT_EQ(neighbour, m_canvas.inkIn(k_minimizeArea));
}

TEST_F(CaptionDrawTest, PressingDarkensThePlate)
{
   m_buttons.setHovered(CaptionButton::Close);
   draw();
   const Pixel hovered {m_canvas.at(164, 14)};
   m_buttons.setPressed(CaptionButton::Close);
   draw();

   EXPECT_GT(m_canvas.at(164, 14).alpha, hovered.alpha);
   EXPECT_GT(hovered.red, hovered.blue);   // close is the red one
}

TEST_F(CaptionDrawTest, TheAccentColorsThePlate)
{
   m_buttons.setAccent(0.0f, 1.0f, 0.0f);
   m_buttons.setHovered(CaptionButton::Minimize);
   draw();

   EXPECT_GT(m_canvas.at(92, 14).green, 0);
   EXPECT_EQ(0, m_canvas.at(92, 14).red);
}

TEST_F(CaptionDrawTest, NothingIsDrawnOutsideTheButtons)
{
   m_buttons.setMaximized(true);
   m_buttons.setPressed(CaptionButton::Maximize);
   draw();

   EXPECT_EQ(0, m_canvas.inkIn({0, 0, 86, 60}));
   EXPECT_EQ(0, m_canvas.inkIn({0, 38, 200, 60}));
}

// ---------------------------------------------------------------------------------------
// Viewport controls: hit test
// ---------------------------------------------------------------------------------------

namespace
{
   // Centre of the header button 'slot' and of the item 'index' in a stacked panel.
   constexpr float headerX(int slot) { return k_width * 0.5f + (slot - 1) * 69.0f; }
   constexpr float k_headerY {70.0f};
   constexpr float k_panelTop {48.0f + 45.0f + 12.0f};

   constexpr float itemY(int card, int index, int itemsInFirstCard)
   {
      const float firstCard {21.0f + itemsInFirstCard * 60.0f + (itemsInFirstCard - 1) * 9.0f};
      return k_panelTop + card * (firstCard + 12.0f) + 10.5f + index * 69.0f + 30.0f;
   }

   struct ItemCase
   {
      VpHeader header;
      int      card;
      int      index;
      int      itemsInFirstCard;
      VpItem   item;
   };

   std::unique_ptr<OViewportControls> enabledControls(VpHeader open = VpHeader::None)
   {
      auto controls = std::make_unique<OViewportControls>();
      controls->setEnabled(true);
      controls->setOpenHeader(open);
      return controls;
   }
}

TEST(ViewportControlsTest, FindsItsHeaders)
{
   const auto controls = enabledControls();
   for (const VpHeader header : {VpHeader::Scene, VpHeader::View, VpHeader::Render})
      EXPECT_TRUE((VpHit {header, VpItem::None, false}) == controls->hitTest(headerX(static_cast<int>(header)), k_headerY, k_width));

   EXPECT_TRUE(VpHit {} == controls->hitTest(headerX(0) + 34.0f, k_headerY, k_width));   // the gap
   EXPECT_TRUE(VpHit {} == controls->hitTest(headerX(1), 47.0f, k_width));
   EXPECT_TRUE(VpHit {} == controls->hitTest(headerX(1), 93.0f, k_width));
}

TEST(ViewportControlsTest, DisabledControlsIgnoreThePointer)
{
   OViewportControls controls;   // the default before a model is loaded
   controls.setOpenHeader(VpHeader::Scene);
   EXPECT_TRUE(VpHit {} == controls.hitTest(headerX(0), k_headerY, k_width));
   controls.setEnabled(true);
   EXPECT_EQ(VpHeader::Scene, controls.hitTest(headerX(0), k_headerY, k_width).header);
   controls.setEnabled(false);
   EXPECT_TRUE(VpHit {} == controls.hitTest(headerX(0), itemY(0, 0, 2), k_width));
}

TEST(ViewportControlsTest, AClosedPanelIsNotThere)
{
   EXPECT_TRUE(VpHit {} == enabledControls()->hitTest(headerX(0), itemY(0, 0, 2), k_width));
}

class ViewportItemTest : public testing::TestWithParam<ItemCase> {};

TEST_P(ViewportItemTest, IsFoundInItsPanel)
{
   const auto [header, card, index, itemsInFirstCard, item] = GetParam();
   const auto controls = enabledControls(header);
   const float x {headerX(static_cast<int>(header))};

   EXPECT_TRUE((VpHit {VpHeader::None, item, true}) == controls->hitTest(x, itemY(card, index, itemsInFirstCard), k_width));
   EXPECT_TRUE(VpHit {} == controls->hitTest(x + 50.0f, itemY(card, index, itemsInFirstCard), k_width));
}

INSTANTIATE_TEST_CASE_P(Items, ViewportItemTest, testing::Values(
   ItemCase {VpHeader::Scene, 0, 0, 2, VpItem::ShowGrid}, ItemCase {VpHeader::Scene, 0, 1, 2, VpItem::ShowSkybox},
   ItemCase {VpHeader::View, 0, 0, 1, VpItem::ViewPerspective}, ItemCase {VpHeader::View, 1, 0, 1, VpItem::ViewTop},
   ItemCase {VpHeader::View, 1, 1, 1, VpItem::ViewBack}, ItemCase {VpHeader::View, 1, 2, 1, VpItem::ViewLeft},
   ItemCase {VpHeader::View, 1, 3, 1, VpItem::ViewRight}, ItemCase {VpHeader::View, 1, 4, 1, VpItem::ViewBottom},
   ItemCase {VpHeader::Render, 0, 0, 3, VpItem::ShadeLit}, ItemCase {VpHeader::Render, 0, 1, 3, VpItem::ShadeUnlit},
   ItemCase {VpHeader::Render, 0, 2, 3, VpItem::ShadeLightingOnly}, ItemCase {VpHeader::Render, 1, 0, 3, VpItem::FillSolid},
   ItemCase {VpHeader::Render, 1, 1, 3, VpItem::FillWireframe}, ItemCase {VpHeader::Render, 1, 2, 3, VpItem::FillPoint}), );

// A click between two items must not fall through to the camera behind the panel.
TEST(ViewportControlsTest, GapsInsideThePanelBelongToIt)
{
   const auto controls = enabledControls(VpHeader::View);

   EXPECT_TRUE((VpHit {VpHeader::None, VpItem::None, true}) == controls->hitTest(headerX(1), k_panelTop + 5.0f, k_width));
   EXPECT_TRUE((VpHit {VpHeader::None, VpItem::None, true}) == controls->hitTest(headerX(1), k_panelTop + 81.0f + 6.0f, k_width));
}

// In a narrow window the panel is pushed back inside instead of leaving on the left.
TEST(ViewportControlsTest, PanelsStayInsideANarrowWindow)
{
   const auto controls = enabledControls(VpHeader::Scene);

   EXPECT_EQ(VpItem::ShowGrid, controls->hitTest(10.0f + 10.5f + 1.0f, itemY(0, 0, 2), 150.0f).item);
}

TEST(ViewportControlsTest, RemembersTheOpenHeader)
{
   OViewportControls controls;
   EXPECT_EQ(VpHeader::None, controls.openHeader());
   controls.setOpenHeader(VpHeader::Render);
   EXPECT_EQ(VpHeader::Render, controls.openHeader());
}

// ---------------------------------------------------------------------------------------
// Viewport controls: drawing
// ---------------------------------------------------------------------------------------

namespace
{
   class ViewportControlsDrawTest : public testing::Test
   {
      protected:
         std::vector<Pixel> draw(void)
         {
            return m_canvas.paint([this](auto* context, auto* dwrite) { m_controls->draw(context, dwrite, k_width); });
         }

         // Whether 'state' looks different from the default one while 'header' is open.
         bool differs(VpHeader header, const VpState& state)
         {
            m_controls->setOpenHeader(header);
            m_controls->setState({});
            const std::vector<Pixel> before {draw()};
            m_controls->setState(state);

            return before != draw();
         }

         OffscreenCanvas                    m_canvas {800, 620};
         std::unique_ptr<OViewportControls> m_controls {enabledControls()};
   };
}

TEST_F(ViewportControlsDrawTest, OnlyTheHeadersAreVisibleAtRest)
{
   draw();

   for (int slot {0}; slot < 3; ++slot)
      EXPECT_GT(m_canvas.inkIn({headerX(slot) - 28, 48, headerX(slot) + 28, 93}), 2'000);
   EXPECT_EQ(0, m_canvas.inkIn({0, 95, 800, 620}));
}

TEST_F(ViewportControlsDrawTest, EveryPanelDrawsInsideItsCards)
{
   for (const VpHeader header : {VpHeader::Scene, VpHeader::View, VpHeader::Render}) {
      m_controls->setOpenHeader(header);
      draw();
      const float x {headerX(static_cast<int>(header))};
      EXPECT_GT(m_canvas.inkIn({x - 43, 105, x + 43, 620}), 10'000);
      EXPECT_EQ(0, m_canvas.inkIn({0, 95, x - 45, 620}));
      EXPECT_EQ(0, m_canvas.inkIn({x + 45, 95, 800, 620}));
   }
}

// Each state change has to be visible somewhere, otherwise the menu lies about the scene.
TEST_F(ViewportControlsDrawTest, EveryStateLooksDifferent)
{
   EXPECT_TRUE(differs(VpHeader::Scene, {.showGrid = false}));
   EXPECT_TRUE(differs(VpHeader::Scene, {.showSkybox = false}));
   for (const int value : {1, 2, 3, 4, 5})
      EXPECT_TRUE(differs(VpHeader::View, {.viewPreset = value})) << value;
   for (const int value : {1, 2}) {
      EXPECT_TRUE(differs(VpHeader::Render, {.shadingMode = value})) << value;
      EXPECT_TRUE(differs(VpHeader::Render, {.fillMode = value})) << value;
   }
}

TEST_F(ViewportControlsDrawTest, APressIsVisible)
{
   m_controls->setOpenHeader(VpHeader::Scene);
   const std::vector<Pixel> resting {draw()};
   m_controls->setPressed({VpHeader::None, VpItem::ShowGrid, true});

   EXPECT_TRUE(resting != draw());
}

TEST_F(ViewportControlsDrawTest, HoverAndItsLabelAreVisible)
{
   m_controls->setOpenHeader(VpHeader::Scene);
   m_controls->setState({.showGrid = false});   // a switched-on item is highlighted already
   const std::vector<Pixel> resting {draw()};
   m_controls->setHovered({VpHeader::None, VpItem::ShowGrid, true});
   const std::vector<Pixel> hovered {draw()};
   m_controls->setHoverLabel(L"Show the grid");

   EXPECT_TRUE(resting != hovered);
   EXPECT_TRUE(hovered != draw());
}

TEST_F(ViewportControlsDrawTest, DisabledControlsAreGrayed)
{
   const std::vector<Pixel> enabled {draw()};
   m_controls->setEnabled(false);

   EXPECT_TRUE(enabled != draw());
}

// ---------------------------------------------------------------------------------------
// Axis gizmo
// ---------------------------------------------------------------------------------------

namespace
{
   class AxisGizmoTest : public testing::Test
   {
      protected:
         void draw(const DirectX::XMMATRIX& view)
         {
            m_canvas.paint([&](auto* context, auto* dwrite) { m_gizmo.draw(context, dwrite, viewMatrix(view), 50, 50, 30); });
         }

         // The color on an arm half way to its tip, in screen directions.
         Pixel arm(int x, int y) const { return m_canvas.at(50 + x * 15, 50 + y * 15); }

         OffscreenCanvas m_canvas {100, 100};
         OAxisGizmo      m_gizmo;
   };

   bool mostlyRed(const Pixel& pixel) { return pixel.red > pixel.green && pixel.red > pixel.blue; }
   bool mostlyGreen(const Pixel& pixel) { return pixel.green > pixel.red && pixel.green > pixel.blue; }
   bool mostlyBlue(const Pixel& pixel) { return pixel.blue > pixel.red && pixel.blue > pixel.green; }
}

TEST_F(AxisGizmoTest, ShowsXToTheRightAndYUp)
{
   draw(DirectX::XMMatrixIdentity());

   EXPECT_TRUE(mostlyRed(arm(1, 0)));
   EXPECT_TRUE(mostlyGreen(arm(0, -1)));
   EXPECT_EQ(k_clearPixel, arm(-1, 0));   // negative axes have a ring only
   EXPECT_EQ(k_clearPixel, arm(0, 1));
}

TEST_F(AxisGizmoTest, FollowsTheCamera)
{
   draw(DirectX::XMMatrixRotationY(-DirectX::XM_PIDIV2));

   EXPECT_TRUE(mostlyBlue(arm(-1, 0)) || mostlyBlue(arm(1, 0)));
   EXPECT_TRUE(mostlyGreen(arm(0, -1)));
}

TEST_F(AxisGizmoTest, IgnoresTheCamerasPosition)
{
   draw(DirectX::XMMatrixTranslation(500, 500, 500));

   EXPECT_TRUE(mostlyRed(arm(1, 0)));
   EXPECT_EQ(0, m_canvas.inkIn({0, 0, 100, 5}));
}

// ---------------------------------------------------------------------------------------
// The whole HUD
// ---------------------------------------------------------------------------------------

namespace
{
   class HudSourceTest : public testing::Test
   {
      protected:
         std::vector<Pixel> draw(void)
         {
            return m_canvas.paint([this](auto* context, auto* dwrite) { m_hud.drawHud(context, dwrite, 800, 620); });
         }

         // Applies one change on top of the earlier ones and tells whether the picture followed.
         bool changes(const std::function<void(OAyzitHudSource&)>& change)
         {
            const std::vector<Pixel> before {draw()};
            change(m_hud);

            return before != draw();
         }

         static constexpr D2D1_RECT_F k_fpsArea {18, 18, 200, 50};
         static constexpr D2D1_RECT_F k_infoArea {18, 54, 200, 300};
         static constexpr D2D1_RECT_F k_gizmoArea {10, 535, 90, 612};

         OffscreenCanvas m_canvas {800, 620};
         OAyzitHudSource m_hud;
   };
}

TEST_F(HudSourceTest, BeforeAModelIsLoadedTheBackgroundIsPlain)
{
   m_hud.setModelInfo(L"name", L"stats");
   draw();

   EXPECT_EQ(255, m_canvas.at(400, 400).alpha);
   EXPECT_EQ(m_canvas.at(400, 400), m_canvas.at(48, 572));   // no gizmo
   EXPECT_EQ(m_canvas.at(400, 400), m_canvas.at(25, 65));    // no info
}

TEST_F(HudSourceTest, WithAModelTheSceneShowsThrough)
{
   m_hud.setModelLoaded(true);
   m_hud.setModelInfo(L"robot.fbx", L"Meshes: 1");
   m_hud.setRenderFps(144.4);
   draw();

   EXPECT_EQ(k_clearPixel, m_canvas.at(400, 400));
   EXPECT_GT(m_canvas.inkIn(k_fpsArea), 0);
   EXPECT_GT(m_canvas.inkIn(k_infoArea), 0);
   EXPECT_GT(m_canvas.inkIn(k_gizmoArea), 0);
}

TEST_F(HudSourceTest, ReadoutsCanBeHidden)
{
   m_hud.setModelLoaded(true);
   m_hud.setModelInfo(L"robot.fbx", L"Meshes: 1");
   m_hud.setShowModelInfo(false);
   draw();
   EXPECT_GT(m_canvas.inkIn(k_fpsArea), 0);
   EXPECT_EQ(0, m_canvas.inkIn(k_infoArea));
   m_hud.setShowFps(false);
   draw();
   EXPECT_EQ(0, m_canvas.inkIn(k_fpsArea));
}

TEST_F(HudSourceTest, TheInfoTakesTheFreePlace)
{
   m_hud.setModelLoaded(true);
   m_hud.setModelInfo(L"robot.fbx", L"Meshes: 1");
   m_hud.setShowFps(false);
   draw();
   EXPECT_GT(m_canvas.inkIn(k_fpsArea), 0);
}

TEST_F(HudSourceTest, FractionsOfAFrameAreRoundedAway)
{
   m_hud.setModelLoaded(true);
   m_hud.setRenderFps(59.6);
   const std::vector<Pixel> rounded {draw()};
   m_hud.setRenderFps(60.0);

   EXPECT_TRUE(rounded == draw());
}

TEST_F(HudSourceTest, EverythingScalesWithTheDisplay)
{
   m_hud.setModelLoaded(true);
   m_hud.setDpiScale(2.0f);
   m_hud.setCaptionHover(CaptionButton::Close);
   draw();

   EXPECT_GT(m_canvas.at(730, 30).alpha, 0);   // the plate starts at (360, 8) DIP
   for (const float invalid : {0.0f, -1.0f}) {
      m_hud.setDpiScale(invalid);
      draw();
      EXPECT_GT(m_canvas.at(764, 14).alpha, 0);
   }
}

TEST_F(HudSourceTest, TheCallersTransformIsRestored)
{
   D2D1_MATRIX_3X2_F after {};
   m_canvas.paint([&](auto* context, auto* dwrite) {
      context->SetTransform(D2D1::Matrix3x2F::Translation(3.0f, 4.0f));
      m_hud.setDpiScale(1.5f);
      m_hud.drawHud(context, dwrite, 800, 620);
      context->GetTransform(&after);
      context->SetTransform(D2D1::Matrix3x2F::Identity());
   });

   EXPECT_EQ(1.0f, after._11);
   EXPECT_EQ(3.0f, after._31);
   EXPECT_EQ(4.0f, after._32);
}

TEST_F(HudSourceTest, ForwardsPointerQuestions)
{
   EXPECT_EQ(CaptionButton::Close, m_hud.captionAt(780, 20, k_width));
   EXPECT_EQ(VpHeader::None, m_hud.viewportControlAt(headerX(1), k_headerY, k_width).header);
   m_hud.setModelLoaded(true);
   EXPECT_EQ(VpHeader::View, m_hud.viewportControlAt(headerX(1), k_headerY, k_width).header);
   m_hud.setViewportOpenHeader(VpHeader::Scene);
   EXPECT_EQ(VpHeader::Scene, m_hud.viewportOpenHeader());
   EXPECT_EQ(VpItem::ShowGrid, m_hud.viewportControlAt(headerX(0), itemY(0, 0, 2), k_width).item);
}

// Every remaining setter reaches the picture.
TEST_F(HudSourceTest, SettersChangeThePicture)
{
   m_hud.setModelLoaded(true);
   m_hud.setViewportOpenHeader(VpHeader::Scene);
   constexpr VpHit k_grid {VpHeader::None, VpItem::ShowGrid, true};

   EXPECT_TRUE(changes([](auto& hud) { hud.setCaptionPressed(CaptionButton::Close); }));
   EXPECT_TRUE(changes([](auto& hud) { hud.setCaptionMaximized(true); }));
   EXPECT_TRUE(changes([](auto& hud) { hud.setViewOrientation(viewMatrix(DirectX::XMMatrixRotationZ(1.0f))); }));
   EXPECT_TRUE(changes([](auto& hud) { hud.setViewportControlState({.showGrid = false}); }));
   EXPECT_TRUE(changes([&](auto& hud) { hud.setViewportControlPressed(k_grid); }));
   EXPECT_TRUE(changes([&](auto& hud) { hud.setViewportControlHover(k_grid); }));
   EXPECT_TRUE(changes([](auto& hud) { hud.setViewportControlHoverLabel(L"Sky"); }));
}

// The UI thread writes while the render thread draws.
TEST_F(HudSourceTest, SettersMayRaceWithDrawing)
{
   std::atomic<bool> done {false};
   std::thread writer {[&] {
      for (int i {0}; i < 2'000; ++i) {
         m_hud.setModelInfo(std::wstring(static_cast<std::size_t>(i % 40), L'x'), L"stats");
         m_hud.setModelLoaded(i % 2 == 0);
      }
      done = true;
   }};
   while (!done)
      draw();
   writer.join();
}
