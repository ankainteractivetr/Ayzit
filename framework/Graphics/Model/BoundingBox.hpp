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

#ifndef ANKA_GRAPHICS_MODEL_BOUNDINGBOX_HPP
#define ANKA_GRAPHICS_MODEL_BOUNDINGBOX_HPP

#include <DirectXMath.h>

#include <cmath>
#include <limits>

namespace anka::Graphics::Model
{
   // An axis-aligned box, the model's coarse size: a mesh's own extent and, once
   // every mesh is placed by its node, the whole scene's. Defaults to the empty
   // box (min above max) so expand() grows it from nothing — the first point
   // becomes both corners. valid() is the empty/non-empty test; center() and
   // size() drive the viewer's auto-framing and the info panel's dimensions.
   struct BoundingBox
   {
      DirectX::XMFLOAT3 min { k_inf,  k_inf,  k_inf};
      DirectX::XMFLOAT3 max {-k_inf, -k_inf, -k_inf};

      bool valid(void) const
      {
         return min.x <= max.x && min.y <= max.y && min.z <= max.z;
      }

      void expand(const DirectX::XMFLOAT3& point)
      {
         min = {(std::min)(min.x, point.x), (std::min)(min.y, point.y), (std::min)(min.z, point.z)};
         max = {(std::max)(max.x, point.x), (std::max)(max.y, point.y), (std::max)(max.z, point.z)};
      }

      void merge(const BoundingBox& other)
      {
         if (other.valid()) {
            expand(other.min);
            expand(other.max);
         }
      }

      DirectX::XMFLOAT3 center(void) const
      {
         return {(min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f, (min.z + max.z) * 0.5f};
      }

      DirectX::XMFLOAT3 size(void) const
      {
         return valid() ? DirectX::XMFLOAT3 {max.x - min.x, max.y - min.y, max.z - min.z}
                        : DirectX::XMFLOAT3 {0.0f, 0.0f, 0.0f};
      }

      float diagonal(void) const
      {
         const DirectX::XMFLOAT3 s {size()};
         return std::sqrt(s.x * s.x + s.y * s.y + s.z * s.z);
      }

   private:

      static constexpr float k_inf {std::numeric_limits<float>::infinity()};
   };
}

#endif // ANKA_GRAPHICS_MODEL_BOUNDINGBOX_HPP
