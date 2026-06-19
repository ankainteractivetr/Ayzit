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

#ifndef ANKA_GRAPHICS_ANIMATION_SKELETONPOSE_HPP
#define ANKA_GRAPHICS_ANIMATION_SKELETONPOSE_HPP

#include <DirectXMath.h>

#include <vector>

namespace anka::Graphics::Animation
{
   // The output of sampling a skeleton at one instant — the two transform sets a
   // renderer needs for that frame, both in the row-vector / row-major convention
   // the rest of the model uses (a renderer transposes them only when it writes
   // them to a constant buffer, exactly as it does its world matrices).
   //
   //   * nodeGlobals — every node's accumulated world transform under the current
   //     pose, one per Model::nodes entry. A rigid (unskinned) mesh is drawn with
   //     its node's world taken from here.
   //   * bonePalette — the final skinning matrix per Model::bones entry,
   //     offset · nodeGlobal[node], that the skinning vertex shader blends. The
   //     palette stays in world space (globalInverse deliberately omitted), so a
   //     skinned draw is placed with gWorld = identity. One per bone.
   //
   // A reusable scratch buffer: the renderer keeps one and re-poses into it every
   // frame, so steady-state animation allocates nothing.
   struct SkeletonPose
   {
      std::vector<DirectX::XMFLOAT4X4> nodeGlobals;
      std::vector<DirectX::XMFLOAT4X4> bonePalette;
   };
}

#endif // ANKA_GRAPHICS_ANIMATION_SKELETONPOSE_HPP
