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

#ifndef AYZIT_PATHS_AYZITPATHS_HPP
#define AYZIT_PATHS_AYZITPATHS_HPP

#include <filesystem>

namespace ayzit::Paths
{
   // The one writable directory every user-data file shares — for now just
   // settings.ini. It is %LOCALAPPDATA%\Ayzit, created on first use, because the
   // install directory (Program Files under an installer) is read-only for
   // standard users, where saving settings would silently fail. Falls back to
   // the executable's own directory only when the shell cannot resolve
   // LocalAppData, so a usable path is always returned.
   std::filesystem::path userDataDirectory(void);
}

#endif // AYZIT_PATHS_AYZITPATHS_HPP
