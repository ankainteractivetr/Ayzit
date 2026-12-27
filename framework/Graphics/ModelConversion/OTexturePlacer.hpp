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

#ifndef ANKA_GRAPHICS_MODELCONVERSION_OTEXTUREPLACER_HPP
#define ANKA_GRAPHICS_MODELCONVERSION_OTEXTUREPLACER_HPP

#include <string>

struct aiScene;   // forward declaration only — no Assimp header leaks from here

namespace anka::Graphics::ModelConversion
{
   // Assimp's writers copy the texture PATH into the output but (for external
   // images) never the image itself, so a converted model reopens untextured
   // unless its images travel with it. This pass runs BEFORE the export and
   // rewrites the scene's material references to match what it puts on disk.
   class OTexturePlacer final
   {
      public:

         // Re-points references that do not resolve as written (an absolute path
         // from the artist's machine, say) at the same-named file found beside
         // the model or in its "textures" folder, so Assimp's embed step can
         // load them.
         void repairReferences(aiScene& scene, const std::wstring& sourcePath) const;

         // Puts every texture the materials cite beside 'outputPath' and makes
         // the references relative to it. 'extractEmbedded' also writes images
         // stored inside the scene out as files, for formats that cannot carry
         // them; otherwise those are left to the format's own writer. An existing
         // file with different content is never overwritten.
         void placeBesideOutput(aiScene& scene, const std::wstring& sourcePath,
                                const std::wstring& outputPath, bool extractEmbedded) const;
   };
}

#endif // ANKA_GRAPHICS_MODELCONVERSION_OTEXTUREPLACER_HPP
