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

#ifndef ANKA_GRAPHICS_MODELCONVERSION_IMODELEXPORTER_HPP
#define ANKA_GRAPHICS_MODELCONVERSION_IMODELEXPORTER_HPP

#include "ModelConversionRequest.hpp"

#include <string>
#include <vector>

namespace anka::Graphics::ModelConversion
{
   // The fully resolved unit of export work the converter hands to a backend: an
   // absolute outputPath (already composed from directory/name/extension) and the
   // chosen Assimp format id. Splitting "what the user asked" (the request) from
   // "what the backend does" (this job) keeps the exporter free of path-building
   // and format-lookup logic — it just writes sourcePath to outputPath as formatId.
   struct ModelExportJob
   {
      std::wstring sourcePath;
      std::wstring outputPath;
      std::wstring formatId;
      bool         embedTextures {true};
   };

   // Strategy: one model-exporting backend (Assimp today). It is the write-side
   // mirror of IModelDecoder — where the decoder turns a file into a Model, the
   // exporter writes a source model back out in another format.
   //
   // Deliberately *not* an IObject: an exporter has no identity, no name, no id —
   // it is a pure algorithm. Keeping the interface minimal is the whole point, so
   // new output formats arrive as a richer backend, never as edits to the
   // converter that drives the chain (Open/Closed).
   class IModelExporter
   {
      public:

         virtual ~IModelExporter() noexcept = default;

         // Returns true iff this backend wrote 'job.sourcePath' to 'job.outputPath'
         // in 'job.formatId'.
         virtual bool exportModel(const ModelExportJob& job) const = 0;

         // The formats this backend can write, each carrying its Assimp id, the
         // dot-less file extension it produces, and a display label. The converter
         // offers their union (deduped by id) and resolves a request's extension
         // from this list.
         virtual std::vector<WritableModelFormat> exportableFormats(void) const = 0;
   };
}

#endif // ANKA_GRAPHICS_MODELCONVERSION_IMODELEXPORTER_HPP
