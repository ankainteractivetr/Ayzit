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

#ifndef ANKA_GRAPHICS_MODELCONVERSION_OROTATIONKEYREFINER_HPP
#define ANKA_GRAPHICS_MODELCONVERSION_OROTATIONKEYREFINER_HPP

#include <memory>

struct aiScene;   // forward declaration only — no Assimp header leaks from here

namespace anka::Graphics::ModelConversion
{
   // FBX stores rotation animation as three Euler-angle curves, and Assimp's
   // FBX writer converts every quaternion key to Euler independently, clamped
   // to ±180° with no continuity filter. Whenever two neighbouring keys land
   // on different Euler branches (a limb swinging across the ±180° cut), the
   // written curves take the long way around: the pose is exact ON each key
   // but everything BETWEEN them interpolates through garbage — measured up to
   // ~180° of flailing on rigged clips that are perfect in glTF and COLLADA.
   //
   // The branch choice is deterministic (the writer uses aiMatrix4x4's own
   // Decompose), so this pass can predict every Euler value the exporter will
   // emit. It subdivides ONLY the segments whose predicted Euler step is too
   // large, inserting spherically interpolated keys until each sub-segment's
   // Euler path is short — or the segment is a fraction of a millisecond, so
   // an unavoidable branch cut becomes an imperceptible sliver instead of a
   // frame-long flail. Position/scale keys and well-behaved rotation segments
   // are left untouched.
   //
   // A SCOPE GUARD, not an in-place edit: the grown key arrays live inside
   // this object, each refined channel is pointed at them for the export, and
   // the destructor puts the original Assimp-owned arrays back. Memory never
   // changes owners across the Assimp DLL boundary — the app and the release
   // DLL run different CRT heaps in a Debug build, so either side freeing the
   // other's allocation would corrupt the heap. Destroy the refiner while the
   // scene is still alive (declare it AFTER the Assimp::Importer). Expects
   // clip timelines already in seconds (run OAnimationRetimer first); only
   // worth applying for targets whose writer stores Euler curves (fbx / fbxa).
   class ORotationKeyRefiner final
   {
      public:

         ORotationKeyRefiner();

         // Restores every refined channel's original key array.
         ~ORotationKeyRefiner() noexcept;

         ORotationKeyRefiner(const ORotationKeyRefiner&)            = delete;
         ORotationKeyRefiner& operator=(const ORotationKeyRefiner&) = delete;

         // Subdivides Euler-unsafe rotation segments of every animation
         // channel in 'scene', pointing affected channels at replacement key
         // arrays owned by this object until it is destroyed.
         void refineForEulerExport(aiScene& scene);

      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // ANKA_GRAPHICS_MODELCONVERSION_OROTATIONKEYREFINER_HPP
