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

#ifndef AYZIT_VIEWPORT_OAYZITHUDSOURCE_HPP
#define AYZIT_VIEWPORT_OAYZITHUDSOURCE_HPP

#include "framework/Graphics/Compositor/IHudSource.hpp"
#include "framework/Graphics/Overlay/OCaptionButtons.hpp"
#include "framework/Graphics/Overlay/OViewportControls.hpp"

#include <DirectXMath.h>

#include <memory>
#include <string>

namespace ayzit::Viewport
{
   // Ayzit's on-viewport HUD, painted in Direct2D by the compositor (the
   // viewport-UI rule). Top-left it stacks a large frames-per-second readout (the render
   // worker's true render rate, pushed by the host) and, below it in a smaller font, the
   // loaded model's info block — file name then per-attribute counts. Top-right it
   // draws the always-on window caption buttons (min/max/close): the painter lives
   // here, the host runs the matching window command and feeds hover/pressed/maximized
   // state. Bottom-left it paints a DCC-style X/Y/Z axis gizmo that turns with the
   // camera; the bottom-right is left deliberately clear. With no model loaded it fills
   // the viewport with a neutral studio gray instead of the black void. The host pushes
   // the model text through setModelInfo(), each overlay's visibility through the show*
   // setters (driven by the Options dialog), the live camera orientation through
   // setViewOrientation(), the caption state through setCaption*(), and the panel's DPI
   // scale through setDpiScale(); the compositor calls drawHud() each presented frame.
   // DirectWrite formats (device-independent) are cached; brushes are device-dependent
   // and made per frame, so a re-created device is safe.
   class OAyzitHudSource final : public anka::Graphics::Compositor::IHudSource
   {
      public:

         OAyzitHudSource();
         ~OAyzitHudSource() noexcept override;

         OAyzitHudSource(const OAyzitHudSource&) = delete;
         OAyzitHudSource& operator=(const OAyzitHudSource&) = delete;

         // The model's file name (first line) and its multi-line stats block, drawn
         // beneath the FPS readout when a model is loaded and the overlay is on.
         void setModelInfo(const std::wstring& name, const std::wstring& stats);

         // Whether a model is loaded — gates the model-info block and the gizmo.
         void setModelLoaded(bool loaded);

         void setShowFps(bool show);
         void setShowModelInfo(bool show);

         // The renderer's actual frame rate shown by the readout: capped to the monitor refresh
         // when vsync is on, free-running when off. Pushed by the host each frame.
         void setRenderFps(double fps);

         // The camera's world->view matrix; only its rotation orients the gizmo.
         void setViewOrientation(const DirectX::XMFLOAT4X4& view);

         // The viewport panel's composition (DPI) scale, so the HUD lays out in DIPs
         // and the compositor's pixel-sized target stays crisp at any scale.
         void setDpiScale(float scale);

         // The Direct2D window caption buttons (min/max/close), always shown top-right.
         // The host feeds hover/pressed/maximized state and asks which button a pointer
         // (in DIPs) hits so it can run the matching window command.
         void setCaptionHover(anka::Graphics::Overlay::CaptionButton button);
         void setCaptionPressed(anka::Graphics::Overlay::CaptionButton button);
         void setCaptionMaximized(bool maximized);
         anka::Graphics::Overlay::CaptionButton captionAt(float xDip, float yDip, float widthDip) const;

         // The Direct2D viewport-controls menu (Scene / View / Render), drawn top-centre.
         // The host pushes its selection + open dropdown + hover/pressed state, and asks
         // which header/item a pointer (in DIPs) hits so it can run the matching command.
         // It is enabled (interactive, full-color) only once a model is loaded.
         void setViewportControlState(const anka::Graphics::Overlay::VpState& state);
         void setViewportOpenHeader(anka::Graphics::Overlay::VpHeader header);
         anka::Graphics::Overlay::VpHeader viewportOpenHeader(void) const;
         void setViewportControlHover(const anka::Graphics::Overlay::VpHit& hit);
         void setViewportControlPressed(const anka::Graphics::Overlay::VpHit& hit);
         void setViewportControlHoverLabel(const std::wstring& label);
         anka::Graphics::Overlay::VpHit viewportControlAt(float xDip, float yDip, float widthDip) const;

         void drawHud(ID2D1DeviceContext* context, IDWriteFactory* dwrite, float widthPx, float heightPx) override;

      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // AYZIT_VIEWPORT_OAYZITHUDSOURCE_HPP
