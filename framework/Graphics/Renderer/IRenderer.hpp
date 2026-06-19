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

#ifndef ANKA_GRAPHICS_RENDERER_IRENDERER_HPP
#define ANKA_GRAPHICS_RENDERER_IRENDERER_HPP

#include "framework/Core/Object/IObject.hpp"

namespace anka::Graphics::Renderer
{
   // Backend-agnostic renderer contract: the lifecycle every renderer shares,
   // independent of the graphics API behind it (Direct2D, Direct3D, ...). The
   // host owns and drives a renderer through this base without knowing which
   // dimension draws; the drawing surface itself is reached through a
   // specialization — I2DRenderer for the Direct2D path (and, later, a 3D one).
   class IRenderer : public anka::Core::Object::IObject
   {
      public:

         virtual ~IRenderer() noexcept override = default;

         // Acquire the backend's device and the resources drawing needs;
         // returns false if the backend is unavailable. Calling it while
         // already initialized is a no-op that still reports success.
         virtual bool initialize(void) = 0;

         // Release everything initialize() acquired and return to the down
         // state; safe to call when already down.
         virtual bool deinitialize(void) = 0;
   };
}

#endif // ANKA_GRAPHICS_RENDERER_IRENDERER_HPP
