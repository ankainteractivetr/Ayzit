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

#ifndef AYZIT_TESTS_REGISTRY_SANDBOX_HPP
#define AYZIT_TESTS_REGISTRY_SANDBOX_HPP

#include <windows.h>

#include <memory>
#include <optional>
#include <string>

namespace ayzit::Tests
{
   // Redirects HKEY_CURRENT_USER and HKEY_LOCAL_MACHINE of this process to a private scratch
   // key for the lifetime of the object (RAII). The registrar under test believes it writes the
   // real hives; the user's file associations are never touched.
   class RegistrySandbox final
   {
      public:
         RegistrySandbox();
         ~RegistrySandbox() noexcept;

         RegistrySandbox(const RegistrySandbox&) = delete;
         RegistrySandbox& operator=(const RegistrySandbox&) = delete;

         // False when Windows refused the redirection; a test must then not go on.
         bool active(void) const noexcept;

         // Reads through the redirection. An empty value name addresses the default value.
         static std::optional<std::wstring> value(HKEY root, const std::wstring& key, const std::wstring& name = {});
         static bool                        exists(HKEY root, const std::wstring& key);
         static void                        write(HKEY root, const std::wstring& key, const std::wstring& name, const std::wstring& data);

      private:
         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // !AYZIT_TESTS_REGISTRY_SANDBOX_HPP
