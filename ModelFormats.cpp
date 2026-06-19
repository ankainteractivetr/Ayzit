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
#include "ModelFormats.hpp"
#include "framework/Graphics/Model/OModelFileReader.hpp"

#include <algorithm>
#include <array>
#include <cwctype>
#include <string>
#include <vector>

using anka::Graphics::Model::OModelFileReader;

namespace
{
   // Generic extensions the importer claims that are NOT model-specific, so a
   // viewer must not seize them as file associations. Lower-case, dotted.
   constexpr std::array<std::wstring_view, 2> k_genericExtensions {L".xml", L".raw"};

   std::wstring toLower(std::wstring text)
   {
      std::transform(text.begin(), text.end(), text.begin(),
                     [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
      return text;
   }

   bool isGeneric(const std::wstring& extension)
   {
      const std::wstring lowered {toLower(extension)};
      return std::find(k_genericExtensions.begin(), k_genericExtensions.end(), lowered)
             != k_genericExtensions.end();
   }
}

// -----------------------------------------------------------------------------
std::vector<std::wstring> ayzit::Formats::supportedModelExtensions(void)
{
   return OModelFileReader::getInstance().supportedExtensions();
}
// -----------------------------------------------------------------------------
std::vector<std::wstring> ayzit::Formats::shellRegisterableExtensions(void)
{
   std::vector<std::wstring> safe;

   for (const std::wstring& extension : supportedModelExtensions())
      if (!isGeneric(extension))
         safe.push_back(extension);

   return safe;
}
// -----------------------------------------------------------------------------
