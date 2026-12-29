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
#include "TemporaryDirectory.hpp"

#include <atomic>
#include <iterator>

using namespace ayzit::Tests;
namespace fs = std::filesystem;

namespace
{
   fs::path makeUniquePath(void)
   {
      static std::atomic<unsigned> s_counter {0};

      return fs::temp_directory_path() /
         (L"AyzitTests_" + std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(++s_counter));
   }
}

// ---------------------------------------------------------------------------------------

TemporaryDirectory::TemporaryDirectory() :
   m_path {makeUniquePath()}
{
   fs::create_directories(m_path);
}

// ---------------------------------------------------------------------------------------

// A destructor must never throw: a folder that cannot be removed must not fail a test.
TemporaryDirectory::~TemporaryDirectory() noexcept
{
   std::error_code ignored;
   fs::remove_all(m_path, ignored);
}

// ---------------------------------------------------------------------------------------

std::wstring TemporaryDirectory::file(std::wstring_view relativePath) const
{
   return (m_path / relativePath).wstring();
}

// ---------------------------------------------------------------------------------------

std::wstring TemporaryDirectory::write(std::wstring_view relativePath, std::string_view bytes) const
{
   const fs::path target {m_path / relativePath};
   fs::create_directories(target.parent_path());

   std::ofstream stream {target, std::ios::binary};
   stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));

   return target.wstring();
}

// ---------------------------------------------------------------------------------------

std::string ayzit::Tests::readBytes(const fs::path& path)
{
   std::ifstream stream {path, std::ios::binary};

   return {std::istreambuf_iterator<char> {stream}, std::istreambuf_iterator<char> {}};
}
