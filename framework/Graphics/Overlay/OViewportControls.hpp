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

#ifndef ANKA_GRAPHICS_OVERLAY_OVIEWPORTCONTROLS_HPP
#define ANKA_GRAPHICS_OVERLAY_OVIEWPORTCONTROLS_HPP

#include <memory>
#include <string>

struct ID2D1DeviceContext;
struct IDWriteFactory;

namespace anka::Graphics::Overlay
{
   // The three top-level menus the on-viewport controls expose. The values double as the
   // left-to-right header slot order.
   enum class VpHeader { None = -1, Scene = 0, View = 1, Render = 2 };

   // Every actionable item across the three dropdowns. The View / shading / fill blocks
   // are kept contiguous and in their settings-index order (Perspective..Bottom = 0..5,
   // Lit..LightingOnly = 0..2, Solid..Point = 0..2) so an item maps to its index by
   // subtraction.
   enum class VpItem
   {
      None = -1,
      ShowGrid = 0, ShowSkybox,
      ViewPerspective, ViewTop, ViewBack, ViewLeft, ViewRight, ViewBottom,
      ShadeLit, ShadeUnlit, ShadeLightingOnly,
      FillSolid, FillWireframe, FillPoint
   };

   // The selection the host owns and feeds in; the painter lights the active item in
   // each group from it. Mirrors the persisted [Viewport] settings.
   struct VpState
   {
      bool showGrid {true};
      bool showSkybox {true};
      int  viewPreset {0};    // 0 Perspective .. 5 Bottom
      int  shadingMode {0};   // 0 Lit, 1 Unlit, 2 Lighting-Only
      int  fillMode {0};      // 0 Solid, 1 Wireframe, 2 Point
   };

   // What a point falls on: a header button, an item button, or neither -- plus whether
   // it lies within the open dropdown's chrome (so the host can swallow a stray click
   // inside the panel rather than start an orbit behind it).
   struct VpHit
   {
      VpHeader header {VpHeader::None};
      VpItem   item {VpItem::None};
      bool     insidePanel {false};
   };


   // The viewport-controls menu: three Direct2D header buttons (Scene / View / Render)
   // anchored top-center of the viewport, each opening a dropdown of grouped, rounded
   // icon buttons with active / inactive / hover / disabled states. A pure painter +
   // hit-tester (the OCaptionButtons pattern): it knows nothing about the renderer,
   // camera or settings -- it reflects the state the host feeds it and reports which
   // header / item a point hits so the host can run the matching command. All
   // coordinates are DIPs; the DirectWrite formats are cached, brushes made per call,
   // so a re-created device is safe. Disabled (no model loaded) it draws grayed headers
   // only and reports no hits.
   class OViewportControls
   {
      public:

         OViewportControls();
         ~OViewportControls() noexcept;

         OViewportControls(const OViewportControls&) = delete;
         OViewportControls& operator=(const OViewportControls&) = delete;

         // Live only once a model is loaded; disabled it grays the headers and ignores hits.
         void setEnabled(bool enabled);

         // The current selection (which toggles are on, which radio item is active).
         void setState(const VpState& state);

         // Which dropdown is expanded (None = all closed), owned by the host.
         void setOpenHeader(VpHeader header);
         VpHeader openHeader(void) const;

         // The hovered / pressed element (for the lit / pushed visual), fed by the host.
         void setHovered(const VpHit& hit);
         void setPressed(const VpHit& hit);

         // The localized name of the hovered item, shown in the label strip under the
         // open dropdown (the buttons themselves stay icon-only). Host-supplied so the
         // framework painter stays free of the app's localization.
         void setHoverLabel(const std::wstring& label);

         // Which header / item (if any) the DIP point hits, for a 'widthDip'-wide viewport.
         VpHit hitTest(float xDip, float yDip, float widthDip) const;

         // Paint the headers + the open dropdown anchored to the top-center.
         void draw(ID2D1DeviceContext* context, IDWriteFactory* dwrite, float widthDip);

      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_OVERLAY_OVIEWPORTCONTROLS_HPP
