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

#ifndef ANKA_GRAPHICS_MODELCONVERSION_MODELCONVERSIONREQUEST_HPP
#define ANKA_GRAPHICS_MODELCONVERSION_MODELCONVERSIONREQUEST_HPP

#include <string>

namespace anka::Graphics::ModelConversion
{
   // What to convert and where to put it — the single, self-describing input to
   // IModelConverter (a Parameter Object). Keeping every choice in one value type
   // means convert() never grows a parameter as more options arrive, and the
   // request is trivially copyable across the UI/worker boundary.
   //
   // 'formatId' is an Assimp export format id (e.g. L"fbx", L"glb2"), NOT a file
   // extension: one extension maps to several ids (fbx/fbxa -> .fbx, gltf2/gltf
   // -> .gltf), so only the id names the target unambiguously. The converter
   // derives the extension from the chosen format and composes the output path as
   // outputDirectory / (outputName + "." + extension) — the caller supplies
   // intent, not a hand-built path.
   //
   // 'embedTextures' asks the exporter to inline texture images into the written
   // file. It decides only for the formats that leave the choice open; the others
   // embed always or never, whatever it says (see TextureEmbedding).
   struct ModelConversionRequest
   {
      std::wstring sourcePath;        // model file to read and convert
      std::wstring outputDirectory;   // folder the result is written into
      std::wstring outputName;        // result file name, without extension
      std::wstring formatId;          // Assimp export format id (e.g. L"fbx")
      bool         embedTextures {true};
   };

   // The outcome of a conversion: whether it succeeded and, on success, the full
   // path that was written. An empty outputPath mirrors the failure case so the
   // caller can report success/failure without a second out-parameter.
   struct ModelConversionResult
   {
      bool         success {false};
      std::wstring outputPath;
   };

   // Whether a format carries its texture images inside the written file. Images
   // that are not embedded are placed beside the output.
   enum class TextureEmbedding
   {
      Never,      // it can only refer to image files (OBJ, COLLADA, ...)
      Optional,   // both work, so the user decides (FBX, text glTF)
      Always      // the file is a self-contained package by design (GLB)
   };

   // One selectable target format for the conversion UI: the 'formatId' a
   // ModelConversionRequest carries (and the unique key the window keeps in a
   // ComboBoxItem Tag), the dot-less file 'extension' the output will get, and a
   // display 'label'. The converter hands these out from the live Assimp exporter
   // so the window lists exactly the formats the build can actually write.
   //
   // 'carriesAnimations' says whether the backend actually WRITES animation data
   // into this format — not whether the format could hold it on paper (Assimp's
   // .x writer, for one, drops every clip even though DirectX .x has keyframes).
   // The UI reads it to warn before an animated model is exported to stillness.
   //
   // 'textureEmbedding' tells the UI whether to offer the embed option at all.
   struct WritableModelFormat
   {
      std::wstring     formatId;    // Assimp export id, unique (e.g. L"glb2")
      std::wstring     extension;   // dot-less file extension (e.g. L"glb")
      std::wstring     label;       // display text (e.g. L"glTF Binary (.glb)")
      bool             carriesAnimations {false};
      TextureEmbedding textureEmbedding  {TextureEmbedding::Never};
   };
}

#endif // ANKA_GRAPHICS_MODELCONVERSION_MODELCONVERSIONREQUEST_HPP
