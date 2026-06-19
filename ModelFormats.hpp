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

#ifndef AYZIT_FORMATS_MODELFORMATS_HPP
#define AYZIT_FORMATS_MODELFORMATS_HPP

#include <string>
#include <vector>

namespace ayzit::Formats
{
   // The single source of truth for "what 3D files Ayzit handles", both derived
   // from the model reader's importer so adding a backend extends both at once.

   // Every extension the importer (Assimp) can open, dotted and lower-case — the
   // full set the Open dialog and the viewport drop-target accept, because the
   // user explicitly chose those files.
   std::vector<std::wstring> supportedModelExtensions(void);

   // The subset safe to claim as Windows file associations: the full set MINUS a
   // few generic extensions the importer also lists (e.g. ".xml", ".raw") that
   // would otherwise make Ayzit hijack every XML / camera-raw file on the system.
   // "Open with" and the context-menu verb register exactly this set.
   std::vector<std::wstring> shellRegisterableExtensions(void);
}

#endif // AYZIT_FORMATS_MODELFORMATS_HPP
