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

#ifndef AYZIT_TESTS_MODEL_FILES_HPP
#define AYZIT_TESTS_MODEL_FILES_HPP

#include <cstdint>
#include <string>

// Small, fully known sample assets, produced in code so the repository carries no binaries and
// every expected number can be read next to the test that checks it.
namespace ayzit::Tests::ModelFiles
{
   // An uncompressed 32-bit BMP filled with one color.
   std::string solidBmp(std::uint32_t width, std::uint32_t height, std::uint8_t red, std::uint8_t green, std::uint8_t blue);

   // One right-handed quad (two triangles once triangulated) in the plane z = 3 with corners
   // (0,0) and (2,1), uv, normals, and the material "paint" from "model.mtl".
   std::string quadObj(void);

   // The matching material: red diffuse, plus a diffuse map when 'texture' is not empty.
   std::string quadMtl(const std::string& texture = {});

   // A self-contained glTF: a skinned triangle on two joints ("Hip" > "Knee"), a green 4 x 2
   // texture embedded as a data URI, and the 2 s clip "Wave" with three keys: Knee turns 0, 90
   // and 0 degrees about z, Hip moves to x = 0, 2, 4 over the same keys.
   std::string animatedGltf(void);

   // A DirectX text file: a triangle on the node "Bone" (below "Root"), which moves to x = 0, 1, 0 at the ticks
   // 0, 4800 and 9600. 'ticksPerSecond' of 0 leaves the rate out, as many exporters did.
   std::string animatedX(unsigned int ticksPerSecond);

   // Two disjoint triangles as two instances of one mesh, the second moved by (10, 0, 0).
   std::string instancedGltf(void);
}

#endif // !AYZIT_TESTS_MODEL_FILES_HPP
