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

#ifndef AYZIT_TESTS_TEMPORARY_DIRECTORY_HPP
#define AYZIT_TESTS_TEMPORARY_DIRECTORY_HPP

#include <filesystem>
#include <string>
#include <string_view>

namespace ayzit::Tests
{
   // A unique working folder owned by a single test (RAII).
   //
   // The constructor creates it, the destructor removes it with its content, so nothing stays
   // behind even after a failed test. The name holds the process id and a counter, so parallel shards do not collide.
   class TemporaryDirectory final
   {
      public:
         TemporaryDirectory();
         ~TemporaryDirectory() noexcept;

         TemporaryDirectory(const TemporaryDirectory&) = delete;
         TemporaryDirectory& operator=(const TemporaryDirectory&) = delete;

         const std::filesystem::path& path(void) const noexcept { return m_path; }

         // The text of a path inside the folder (does not create the file).
         std::wstring file(std::wstring_view relativePath) const;

         // Writes the bytes verbatim (no newline translation) and creates parent folders.
         std::wstring write(std::wstring_view relativePath, std::string_view bytes) const;

      private:
         std::filesystem::path m_path;
   };

   // The whole file, byte for byte. A missing file gives an empty string.
   std::string readBytes(const std::filesystem::path& path);
}

#endif // !AYZIT_TESTS_TEMPORARY_DIRECTORY_HPP
