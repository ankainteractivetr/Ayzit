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

#ifndef ANKA_GRAPHICS_COMPOSITOR_IHUDSOURCE_HPP
#define ANKA_GRAPHICS_COMPOSITOR_IHUDSOURCE_HPP

struct ID2D1DeviceContext;
struct IDWriteFactory;

namespace anka::Graphics::Compositor
{
   // What the compositor pulls each frame to paint the on-viewport HUD in Direct2D
   // (per the project rule that all on-viewport UI is Direct2D). The framework
   // compositor stays app-agnostic by drawing through this seam; the app supplies the
   // overlay -- model name, animation clip, fps, an empty-state mark. The context's
   // target (the back buffer) is already set and inside a BeginDraw/EndDraw pair when
   // this is called; the implementation only issues draw calls. widthPx/heightPx are
   // the target's size in PHYSICAL PIXELS (the context is 96 DPI but the target is
   // pixel-sized, so they equal DIPs only at 100% scale); an implementation that wants
   // DIP layout applies its own DPI scale. Draw calls should not let an exception
   // escape -- the compositor's compose pass is not guarded around this call.
   class IHudSource
   {
      public:

         virtual ~IHudSource() noexcept = default;

         virtual void drawHud(ID2D1DeviceContext* context, IDWriteFactory* dwrite, float widthPx, float heightPx) = 0;
   };
}

#endif // ANKA_GRAPHICS_COMPOSITOR_IHUDSOURCE_HPP
