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

#ifndef ANKA_GRAPHICS_COMPOSITOR_ICOMPOSITOR_HPP
#define ANKA_GRAPHICS_COMPOSITOR_ICOMPOSITOR_HPP

#include <cstdint>

struct IDXGISwapChain1;

namespace anka::Graphics::Compositor
{
   class IHudSource;

   // The consumer + presenter end of the renderer. The D3D12 side renders the scene
   // into an offscreen target and signals; the compositor draws that target plus the
   // HUD with Direct2D into its own swap chain's back buffer and presents. It owns the
   // swap chain bound to the GUI's surface, so the GUI binds through swapChain() here
   // (not through the 3D renderer). One presented frame per composeAndPresent().
   class ICompositor
   {
      public:

         virtual ~ICompositor() noexcept = default;

         // Bring the compositor up at this pixel size (after the D3D12 context exists).
         virtual bool initialize(std::uint32_t widthPx, std::uint32_t heightPx) = 0;
         virtual void deinitialize(void) = 0;

         // Re-size the swap chain + re-wrap the (re-created) offscreen target.
         virtual bool resize(std::uint32_t widthPx, std::uint32_t heightPx) = 0;

         // Compose the latest scene + the HUD and present one frame.
         virtual void composeAndPresent(IHudSource& hud) = 0;

         // The swap chain, for the GUI to bind to its panel; null until initialized.
         virtual IDXGISwapChain1* swapChain(void) const = 0;
   };
}

#endif // ANKA_GRAPHICS_COMPOSITOR_ICOMPOSITOR_HPP
