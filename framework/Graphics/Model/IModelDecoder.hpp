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

#ifndef ANKA_GRAPHICS_MODEL_IMODELDECODER_HPP
#define ANKA_GRAPHICS_MODEL_IMODELDECODER_HPP

#include "Model.hpp"

#include <string>
#include <vector>

namespace anka::Graphics::Model
{
   // Strategy: one model-importing backend. Each attempts to decode a file into a
   // Model and reports whether it could, so the reader can walk a chain and stop
   // at the first backend that handles the file — the same shape as the image
   // layer's IImageDecoder. One backend (Assimp) already covers every mainstream
   // format, so the chain has a single link today; the interface stays a chain so
   // a faster special-case decoder can slot in later without touching the reader.
   //
   // extensions() is what each backend declares it can open, so the reader can
   // build the file picker's filter from the union — that is how the app advertises
   // exactly the formats it really supports, with no hand-kept list.
   //
   // Deliberately not an IObject: a decoder has no identity, no name, no id — it
   // is a pure algorithm.
   class IModelDecoder
   {
      public:

         virtual ~IModelDecoder() noexcept = default;

         // Returns true and fills 'model' iff this backend decoded 'path'.
         virtual bool decode(const std::wstring& path, Model& model) const = 0;

         // The dotted, lower-case extensions this backend opens (e.g. L".obj").
         virtual std::vector<std::wstring> extensions(void) const = 0;
   };
}

#endif // ANKA_GRAPHICS_MODEL_IMODELDECODER_HPP
