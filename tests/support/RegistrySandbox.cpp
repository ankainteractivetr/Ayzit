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
#include "RegistrySandbox.hpp"

using ayzit::Tests::RegistrySandbox;

namespace
{
   std::wstring scratchPath(void)
   {
      return L"Software\\AyzitTestsScratch_" + std::to_wstring(GetCurrentProcessId());
   }

   HKEY create(HKEY root, const std::wstring& path)
   {
      HKEY key {nullptr};
      RegCreateKeyExW(root, path.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, nullptr);

      return key;
   }
}

// ---------------------------------------------------------------------------------------

struct RegistrySandbox::Impl
{
   HKEY m_user {create(HKEY_CURRENT_USER, scratchPath() + L"\\HKCU")};
   HKEY m_machine {create(HKEY_CURRENT_USER, scratchPath() + L"\\HKLM")};
   bool m_active {false};

   // The machine hive goes first: once HKCU is redirected, both are private.
   Impl()
   {
      m_active = m_user && m_machine &&
                 RegOverridePredefKey(HKEY_LOCAL_MACHINE, m_machine) == ERROR_SUCCESS &&
                 RegOverridePredefKey(HKEY_CURRENT_USER, m_user) == ERROR_SUCCESS;
   }

   // The real hives come back first, only then can the scratch key be deleted by its path.
   ~Impl()
   {
      RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
      RegOverridePredefKey(HKEY_LOCAL_MACHINE, nullptr);
      RegCloseKey(m_user);
      RegCloseKey(m_machine);
      RegDeleteTreeW(HKEY_CURRENT_USER, scratchPath().c_str());
   }
};

// ---------------------------------------------------------------------------------------

RegistrySandbox::RegistrySandbox() :
   m_pImpl {std::make_unique<Impl>()}
{}

RegistrySandbox::~RegistrySandbox() noexcept = default;

bool RegistrySandbox::active(void) const noexcept
{
   return m_pImpl->m_active;
}

// ---------------------------------------------------------------------------------------

std::optional<std::wstring> RegistrySandbox::value(HKEY root, const std::wstring& key, const std::wstring& name)
{
   DWORD bytes {0};
   if (RegGetValueW(root, key.c_str(), name.c_str(), RRF_RT_REG_SZ, nullptr, nullptr, &bytes) != ERROR_SUCCESS)
      return std::nullopt;

   std::wstring text(bytes / sizeof(wchar_t), L'\0');
   RegGetValueW(root, key.c_str(), name.c_str(), RRF_RT_REG_SZ, nullptr, text.data(), &bytes);
   text.resize(bytes / sizeof(wchar_t) - 1);   // without the terminator

   return text;
}

// ---------------------------------------------------------------------------------------

bool RegistrySandbox::exists(HKEY root, const std::wstring& key)
{
   HKEY opened {nullptr};
   if (RegOpenKeyExW(root, key.c_str(), 0, KEY_READ, &opened) != ERROR_SUCCESS)
      return false;

   RegCloseKey(opened);
   return true;
}

// ---------------------------------------------------------------------------------------

void RegistrySandbox::write(HKEY root, const std::wstring& key, const std::wstring& name, const std::wstring& data)
{
   const HKEY opened {create(root, key)};
   RegSetValueExW(opened, name.c_str(), 0, REG_SZ, reinterpret_cast<const BYTE*>(data.c_str()), static_cast<DWORD>((data.size() + 1) * sizeof(wchar_t)));
   RegCloseKey(opened);
}
