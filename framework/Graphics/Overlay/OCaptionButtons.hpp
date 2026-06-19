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

#ifndef ANKA_GRAPHICS_OVERLAY_OCAPTIONBUTTONS_HPP
#define ANKA_GRAPHICS_OVERLAY_OCAPTIONBUTTONS_HPP

#include <memory>

struct ID2D1DeviceContext;
struct IDWriteFactory;

namespace anka::Graphics::Overlay
{
   // Which custom-chrome window button a point falls on (or none); the values also
   // index the left-to-right slot order.
   enum class CaptionButton { None = -1, Minimize = 0, Maximize = 1, Close = 2 };

   // The three custom-chrome window buttons (minimize, maximize/restore, close)
   // drawn in Direct2D at the top-right of a viewport whose window hosts its own
   // chrome over the render surface (no XAML caption). A pure painter + hit-tester:
   // it knows nothing about the window, it only reports which button a point hits so
   // the host can run the matching command, and reflects the hover / pressed /
   // maximized state the host feeds it. All coordinates are DIPs (the caller applies
   // any DPI scale to the context). The glyph format is device-independent and
   // cached; brushes are made per call, so a re-created device is safe.
   class OCaptionButtons
   {
      public:

         OCaptionButtons();
         ~OCaptionButtons() noexcept;

         OCaptionButtons(const OCaptionButtons&) = delete;
         OCaptionButtons& operator=(const OCaptionButtons&) = delete;

         void setAccent(float red, float green, float blue);
         void setHovered(CaptionButton button);
         void setPressed(CaptionButton button);
         void setMaximized(bool maximized);

         // Which button covers the DIP point, for a viewport 'widthDip' wide.
         CaptionButton hitTest(float xDip, float yDip, float widthDip) const;

         // Paint the three buttons anchored to the top-right of a 'widthDip' viewport.
         void draw(ID2D1DeviceContext* context, IDWriteFactory* dwrite, float widthDip);

      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_OVERLAY_OCAPTIONBUTTONS_HPP
