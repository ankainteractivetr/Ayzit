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

#ifndef ANKA_GRAPHICS_RENDERER_LIGHTSET_HPP
#define ANKA_GRAPHICS_RENDERER_LIGHTSET_HPP

#include <DirectXMath.h>

namespace anka::Graphics::Renderer
{
   // The scene's lighting for one frame, with physically-motivated (color-temperature)
   // defaults. The lights' positions/directions live in the per-frame RenderView; their
   // colors + the spot's cone live here. Ambient comes from image-based lighting (the
   // baked irradiance), so no hemisphere term is needed. A plain value type the
   // orchestrator fills and a pass reads.
   struct LightSet
   {
      // The directional sun: a warm midday-daylight key (~5800 K blackbody). rgb =
      // color, a = relative intensity -- the dominant shaper (key:fill ~2.5:1), like
      // Unreal's directional sun.
      DirectX::XMFLOAT4 sunColor {1.00f, 0.96f, 0.90f, 1.00f};

      // The camera spot (viewport headlamp): a subtle near-neutral (~6500 K) fill that
      // reveals whatever the viewer turns to without flattening the sun's modeling.
      // rgb = color, a = relative intensity; the cone half-angles shape its pool.
      DirectX::XMFLOAT4 spotColor {1.00f, 0.98f, 0.96f, 0.40f};
      float spotInnerAngle {0.5236f};   // 30 deg half-angle: full bright within
      float spotOuterAngle {0.7854f};   // 45 deg half-angle: falls to zero by here
   };
}

#endif // ANKA_GRAPHICS_RENDERER_LIGHTSET_HPP
