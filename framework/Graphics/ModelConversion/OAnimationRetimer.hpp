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

#ifndef ANKA_GRAPHICS_MODELCONVERSION_OANIMATIONRETIMER_HPP
#define ANKA_GRAPHICS_MODELCONVERSION_OANIMATIONRETIMER_HPP

#include <string>

struct aiScene;   // forward declaration only — no Assimp header leaks from here

namespace anka::Graphics::ModelConversion
{
   // Assimp scenes time animation keys in "ticks", scaled to real time by each
   // clip's ticksPerSecond — and that rate is whatever the SOURCE format's
   // importer chose (FBX arrives at the file's frame rate, glTF in milliseconds).
   // Assimp's exporters disagree about that unit: FBX and glTF divide by the
   // rate correctly, but COLLADA writes raw tick values as seconds, so a
   // converted animation plays 30x-1000x too slow (or fast, for sub-second
   // rates). Measured with Assimp 6.0.5: a 0.633 s FBX clip became a 19 s DAE.
   //
   // The cure is one lossless rescale: retimeToSeconds() converts every clip so
   // ONE TICK IS ONE SECOND. Exporters that honor the rate divide by 1 (a
   // no-op), and exporters that assume seconds are handed exactly seconds —
   // every animation-capable format then writes true wall-clock timing.
   //
   // Stateless like the exporter it serves; the single Assimp-facing call keeps
   // all <assimp/...> includes inside the .cpp.
   class OAnimationRetimer final
   {
      public:

         OAnimationRetimer() = default;

         ~OAnimationRetimer() noexcept = default;

         // Rescales every animation in 'scene' (node, mesh and morph channels,
         // plus each clip's duration) to a one-tick-per-second timeline. Clips
         // that carry no rate (ticksPerSecond == 0) are read at the default of the
         // source file's format, exactly like the viewer's decoder does, so an
         // export always matches what the viewport played.
         void retimeToSeconds(aiScene& scene, const std::wstring& sourcePath) const;
   };
}

#endif // ANKA_GRAPHICS_MODELCONVERSION_OANIMATIONRETIMER_HPP
