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

#ifndef ANKA_GRAPHICS_MODEL_MODELTEXTURE_HPP
#define ANKA_GRAPHICS_MODEL_MODELTEXTURE_HPP

#include "framework/Graphics/Image/DecodedImage.hpp"

#include <string>

namespace anka::Graphics::Model
{
   // A material's texture, already decoded to pixels at load time — whether it
   // lived in an external file beside the model or was embedded inside it, both
   // funnel through the framework's image decode layer into one DecodedImage, so
   // a consumer never branches on where it came from. Pixels are 32-bit BGRA,
   // top-down, premultiplied alpha: the framework image contract (a sampler that
   // wants straight alpha divides by it). Owned in Model::textures and referenced
   // by index, so a file shared by many materials is decoded once.
   struct ModelTexture
   {
      // The original reference from the material — a relative file path, or the
      // "*N" form for an embedded texture. Identity for de-duplication.
      std::wstring source;

      Image::DecodedImage image;

      std::uint32_t width(void) const
      {
         return image.width();
      }

      std::uint32_t height(void) const
      {
         return image.height();
      }
   };
}

#endif // ANKA_GRAPHICS_MODEL_MODELTEXTURE_HPP
