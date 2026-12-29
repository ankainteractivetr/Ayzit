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

#include "pch.h"
#include "AnimationTickRate.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iterator>


namespace
{
   constexpr double k_genericTicksPerSecond {25.0};   // Assimp's own documented fallback

   struct FormatRate
   {
      const wchar_t* extension;
      double         ticksPerSecond;
   };

   // The formats that Assimp hands over without a rate when the file omits it.
   constexpr FormatRate k_formatRates[] {
      {L".x",   4800.0},   // DirectX: the default of the AnimTicksPerSecond template
      {L".b3d",   60.0},   // Blitz3D: the default of the ANIM chunk's frame rate
      {L".3ds",   30.0},   // 3D Studio: keys are frames, and the format cannot state a rate at all
      {L".prj",   30.0}    // a 3D Studio project, the same structure
   };
}


// -----------------------------------------------------------------------------
// Animation tick rate
// -----------------------------------------------------------------------------

double anka::Graphics::Model::defaultTicksPerSecond(const std::wstring& sourcePath)
{
   const std::wstring extension {std::filesystem::path {sourcePath}.extension().wstring()};

   const auto found = std::find_if(std::begin(k_formatRates), std::end(k_formatRates),
      [&extension](const FormatRate& rate) { return _wcsicmp(rate.extension, extension.c_str()) == 0; });

   return found != std::end(k_formatRates) ? found->ticksPerSecond : k_genericTicksPerSecond;
}
// -----------------------------------------------------------------------------
double anka::Graphics::Model::resolveTicksPerSecond(double stated, const std::wstring& sourcePath)
{
   return std::isfinite(stated) && stated > 0.0 ? stated : defaultTicksPerSecond(sourcePath);
}
// -----------------------------------------------------------------------------
