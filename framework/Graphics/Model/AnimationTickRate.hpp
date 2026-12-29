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

#ifndef ANKA_GRAPHICS_MODEL_ANIMATIONTICKRATE_HPP
#define ANKA_GRAPHICS_MODEL_ANIMATIONTICKRATE_HPP

#include <string>

namespace anka::Graphics::Model
{
   // Animation keys are timed in "ticks", and a file normally states how many of them make a
   // second. Some leave it out because their format defines a default; Assimp then reports a
   // rate of 0 and the default is ours to apply. Guessing one number for all formats plays the
   // clip at a wrong speed -- a DirectX .x file read at 25 instead of 4800 runs 192x too slow.
   //
   // The viewer and the converter both ask here, so an exported clip always keeps the speed the
   // viewport showed.

   // The ticks per second a file in the format of 'sourcePath' (told by its extension) means
   // when it states none; Assimp's documented 25 for a format without a default of its own.
   double defaultTicksPerSecond(const std::wstring& sourcePath);

   // The rate to use for a clip: the 'stated' one when the file gives a usable value, else the
   // default of its format.
   double resolveTicksPerSecond(double stated, const std::wstring& sourcePath);
}

#endif // ANKA_GRAPHICS_MODEL_ANIMATIONTICKRATE_HPP
