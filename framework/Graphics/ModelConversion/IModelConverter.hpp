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

#ifndef ANKA_GRAPHICS_MODELCONVERSION_IMODELCONVERTER_HPP
#define ANKA_GRAPHICS_MODELCONVERSION_IMODELCONVERTER_HPP

#include "ModelConversionRequest.hpp"
#include "framework/Core/Object/IObject.hpp"

#include <vector>

namespace anka::Graphics::ModelConversion
{
   // Facade over the re-import -> export pipeline. It hides that a conversion is
   // really "read the source model with Assimp, then write it back out in the
   // chosen format": the window asks for a ModelConversionRequest to be fulfilled
   // and gets back a ModelConversionResult, learning nothing about Assimp.
   //
   // The single convert() entry point is the whole surface, so the UI depends only
   // on this abstraction (Dependency Inversion) and new export backends are added
   // by extending the exporter chain behind the facade, never by touching callers.
   class IModelConverter : public anka::Core::Object::IObject
   {
      public:

         virtual ~IModelConverter() noexcept override = default;

         // Reads request.sourcePath and writes it back in request.formatId; the
         // result reports success and the full path that was written.
         virtual ModelConversionResult convert(const ModelConversionRequest& request) const = 0;

         // Every format the exporter chain can write, enumerated from Assimp at
         // runtime and deduped by format id. The window lists exactly these, so it
         // never offers a target the linked build cannot produce — no hand-kept
         // list that can drift from the exporter's real capabilities.
         virtual std::vector<WritableModelFormat> writableFormats(void) const = 0;
   };
}

#endif // ANKA_GRAPHICS_MODELCONVERSION_IMODELCONVERTER_HPP
