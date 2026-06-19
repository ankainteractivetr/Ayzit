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

#ifndef ANKA_GRAPHICS_MODEL_MODELINFOTEXT_HPP
#define ANKA_GRAPHICS_MODEL_MODELINFOTEXT_HPP

#include "Model.hpp"

#include <string>

namespace anka::Graphics::Model::ModelInfoText
{
   // Pure Model -> display-string mappers for the "model info" surfaces, the
   // model-side twin of ImageInfoText: they turn the loaded scene's raw counts
   // and extent into exactly what each row shows, em-dash for anything missing,
   // so a panel never reads blank. Deliberately winrt-free (plain std::wstring)
   // so the formatting — grouping digits, rounding the bounding box — stays in
   // the framework, reusable and testable; the view just wraps each result.

   // Thousands-grouped count, e.g. L"1,240,576"; em-dash when zero is meaningless.
   std::wstring meshes(const Model& model);
   std::wstring materials(const Model& model);
   std::wstring textures(const Model& model);
   std::wstring animations(const Model& model);
   std::wstring bones(const Model& model);
   std::wstring vertices(const Model& model);
   std::wstring triangles(const Model& model);

   // How many DISTINCT decoded textures the materials bind to one slot (base color,
   // normal, metallic-roughness, ...), so a panel can itemize which PBR maps a model
   // actually carries rather than show the bare de-duplicated total textures() returns.
   std::size_t slotTextureCount(const Model& model, TextureSlot slot);

   // "W × H × D" of the world-space extent (two decimals); em-dash if degenerate.
   std::wstring dimensions(const Model& model);

   // The importer's format label (e.g. L"Wavefront OBJ"); em-dash if unknown.
   std::wstring format(const Model& model);

   // A ready multi-line block (format, meshes, triangles, ...) for the load dialog.
   std::wstring summary(const Model& model);
}

#endif // ANKA_GRAPHICS_MODEL_MODELINFOTEXT_HPP
