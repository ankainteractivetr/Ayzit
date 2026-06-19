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

#ifndef ANKA_GRAPHICS_MODEL_IMODELFILEREADER_HPP
#define ANKA_GRAPHICS_MODEL_IMODELFILEREADER_HPP

#include "Model.hpp"
#include "framework/Core/Object/IObject.hpp"

#include <string>
#include <vector>

namespace anka::Graphics::Model
{
   // Reads a 3D model file, hiding which backend did the work behind one Model
   // result — the model-side twin of IImageFileReader. read() walks the decoder
   // chain and returns the first backend's Model (empty on failure, so callers
   // branch on Model::empty(), never on a codec). supportedExtensions() reports
   // the union of every backend's formats, the single source of truth for the
   // open dialog's filter and the drag-drop target — so the formats the app
   // advertises are exactly the ones it can actually open.
   class IModelFileReader : public anka::Core::Object::IObject
   {
      public:

         virtual ~IModelFileReader() noexcept override = default;

         // Empty Model when no decoder in the chain could read the file.
         virtual Model read(const std::wstring& path) const = 0;

         // Dotted, lower-case extensions (e.g. L".fbx"), de-duplicated.
         virtual std::vector<std::wstring> supportedExtensions(void) const = 0;
   };
}

#endif // ANKA_GRAPHICS_MODEL_IMODELFILEREADER_HPP
