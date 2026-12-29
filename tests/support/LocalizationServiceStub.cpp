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
#include "framework/Core/Localization/OLocalizationService.hpp"

#include "framework/Core/Object/ObjectIdentity.hpp"

// Link seam: the real OLocalizationService.cpp needs the Windows App SDK resource system
// and is not part of the test project; this file is linked in its place.
//
// It behaves exactly like the real service BEFORE initialize() was called: every key comes
// back as itself. The tests therefore look at the requested key, not at a translation.

using anka::Core::Object::ObjectIdentity;
using namespace anka::Core::Localization;

struct OLocalizationService::Impl
{
   ObjectIdentity m_identity {L"LocalizationServiceStub"};
};

// ---------------------------------------------------------------------------------------

OLocalizationService& OLocalizationService::getInstance()
{
   static OLocalizationService s_instance;
   return s_instance;
}

// ---------------------------------------------------------------------------------------

OLocalizationService::OLocalizationService() :
   m_pImpl {std::make_unique<Impl>()}
{}

OLocalizationService::~OLocalizationService() noexcept = default;

// ---------------------------------------------------------------------------------------

const std::wstring& OLocalizationService::getName(void) const
{
   return m_pImpl->m_identity.name();
}

void OLocalizationService::setName(const std::wstring& name)
{
   m_pImpl->m_identity.setName(name);
}

std::uint64_t OLocalizationService::getId(void) const
{
   return m_pImpl->m_identity.id();
}

// ---------------------------------------------------------------------------------------

void OLocalizationService::initialize(std::optional<std::wstring>)
{}

std::wstring OLocalizationService::text(std::wstring_view key) const
{
   return std::wstring {key};
}
