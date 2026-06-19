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

#ifndef ANKA_GRAPHICS_RENDERER_ORENDERPASSCHAIN_HPP
#define ANKA_GRAPHICS_RENDERER_ORENDERPASSCHAIN_HPP

#include <cstdint>
#include <memory>

namespace anka::Graphics::Renderer
{
   class IRenderPass;
   struct OPassContext;

   // The frame as an ordered list of render passes (Composite over IRenderPass). It
   // fans build / onResize / execute / releaseDevice across its children in insertion
   // order -- a straight walk, not a short-circuiting chain-of-responsibility -- and
   // skips disabled passes on execute. Adding a feature is one add() call; find() lets
   // the host toggle a pass by name. Owns its passes; pimpl keeps the vector private.
   class ORenderPassChain
   {
      public:

         ORenderPassChain();
         ~ORenderPassChain() noexcept;

         ORenderPassChain(const ORenderPassChain&) = delete;
         ORenderPassChain& operator=(const ORenderPassChain&) = delete;

         // Append a pass to the end of the frame (ignored if null).
         void add(std::unique_ptr<IRenderPass> pass);

         // Build every pass once; false (and stops) if any pass fails to build.
         bool build(OPassContext& context);

         void onResize(OPassContext& context, std::uint32_t widthPx, std::uint32_t heightPx);
         void execute(OPassContext& context);
         void releaseDevice(void);

         // The pass with this name(), or null. Non-owning.
         IRenderPass* find(const wchar_t* name) const;

      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_RENDERER_ORENDERPASSCHAIN_HPP
