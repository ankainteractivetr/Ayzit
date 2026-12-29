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

#ifndef ANKA_GRAPHICS_MODELCONVERSION_OASSIMPMODELEXPORTER_HPP
#define ANKA_GRAPHICS_MODELCONVERSION_OASSIMPMODELEXPORTER_HPP

#include "IModelExporter.hpp"

namespace anka::Graphics::ModelConversion
{
   // The one export backend: Open Asset Import Library (Assimp). It writes every
   // format the linked Assimp build can export — FBX, glTF/GLB, OBJ, COLLADA,
   // STL, PLY, 3MF, X3D and more — so "support every format Assimp can convert
   // to" is satisfied by this single strategy, and exportableFormats() reports
   // the exact set at runtime rather than from a hand-maintained list.
   //
   // A conversion RE-IMPORTS the source file with a fresh Assimp::Importer (the
   // viewer's decoder keeps no aiScene around) and hands that scene straight to
   // Assimp::Exporter, so the export preserves the source's right-handed data
   // intact — the file is independent of the viewer's left-handed D3D12 pipeline.
   // Textures are inlined before the exporter runs when the format demands it or
   // leaves the choice to the job and the job asks for it; otherwise they are placed
   // beside the output. Known defects of
   // Assimp's individual writers are compensated for here. Stateless by design: every Assimp call (and <assimp/...>)
   // lives inside the .cpp, so nothing leaks here.
   class OAssimpModelExporter final : public IModelExporter
   {
      public:

         OAssimpModelExporter() = default;

         ~OAssimpModelExporter() noexcept override = default;

         bool exportModel(const ModelExportJob& job) const override;

         std::vector<WritableModelFormat> exportableFormats(void) const override;
   };
}

#endif // ANKA_GRAPHICS_MODELCONVERSION_OASSIMPMODELEXPORTER_HPP
