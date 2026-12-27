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

#ifndef ANKA_GRAPHICS_MODELCONVERSION_OCHANNELKEYALIGNER_HPP
#define ANKA_GRAPHICS_MODELCONVERSION_OCHANNELKEYALIGNER_HPP

#include <memory>

struct aiScene;   // forward declaration only — no Assimp header leaks from here

namespace anka::Graphics::ModelConversion
{
   // Assimp's COLLADA writer bakes position, rotation and scale keys into one
   // matrix per key, and silently SKIPS the data of any channel whose three
   // tracks differ in key count — while still referencing it, which leaves a
   // file no reader can open. Compressed clips (one position key, many rotation
   // keys) are the norm in glTF, so this resamples each such channel onto the
   // union of its key times.
   //
   // A SCOPE GUARD for the same reason as ORotationKeyRefiner: replacement
   // arrays stay app-owned and the originals are restored on destruction, so no
   // allocation crosses the Assimp DLL boundary. Destroy it while the scene is
   // still alive (declare it AFTER the Assimp::Importer).
   class OChannelKeyAligner final
   {
      public:

         OChannelKeyAligner();

         // Restores every aligned channel's original key arrays.
         ~OChannelKeyAligner() noexcept;

         OChannelKeyAligner(const OChannelKeyAligner&)            = delete;
         OChannelKeyAligner& operator=(const OChannelKeyAligner&) = delete;

         void alignChannels(aiScene& scene);

      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_MODELCONVERSION_OCHANNELKEYALIGNER_HPP
