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
#include "OSettingsPresenter.hpp"
#include "framework/Core/Object/ObjectIdentity.hpp"

using namespace ayzit::Settings;
using anka::Core::Object::ObjectIdentity;
using ayzit::Shell::IShellIntegration;

// -----------------------------------------------------------------------------
// OSettingsPresenter::Impl Definition
// -----------------------------------------------------------------------------
struct OSettingsPresenter::Impl
{
   ObjectIdentity m_identity {L"SettingsPresenterObject"};

   IAyzitSettings&    m_settings;
   IShellIntegration& m_integration;

   Impl(IAyzitSettings& settings, IShellIntegration& integration) :
      m_settings    {settings},
      m_integration {integration}
   {}

   // The ini is the source of truth for every toggle; the registry is just the
   // effect an apply reconciles to (via IShellIntegration).
   SettingsState currentState(void) const
   {
      return {.language             = m_settings.getLanguage(),
              .alwaysOnTop          = m_settings.isAlwaysOnTopEnabled(),
              .fileTypesRegistered  = m_settings.isFileTypesRegistrationEnabled(),
              .convertVerbRegistered = m_settings.isConvertVerbRegistrationEnabled(),
              .showFps              = m_settings.isShowFpsEnabled(),
              .showModelInfo        = m_settings.isShowModelInfoEnabled(),
              .vsync                = m_settings.isVsyncEnabled()};
   }

   // The struct's own member initializers ARE the factory defaults.
   static SettingsState defaultState(void)
   {
      return {};
   }

   // Re-read the file first: another window may have written keys since this
   // process loaded, and save() rewrites the whole file from memory.
   void persist(const SettingsState& state)
   {
      m_settings.load();
      m_settings.setLanguage(state.language);
      m_settings.setAlwaysOnTopEnabled(state.alwaysOnTop);
      m_settings.setFileTypesRegistrationEnabled(state.fileTypesRegistered);
      m_settings.setConvertVerbRegistrationEnabled(state.convertVerbRegistered);
      m_settings.setShowFpsEnabled(state.showFps);
      m_settings.setShowModelInfoEnabled(state.showModelInfo);
      m_settings.setVsyncEnabled(state.vsync);
      m_settings.save();
   }

   SettingsApplyResult apply(const SettingsState& state)
   {
      const SettingsApplyResult result {
         .languageChanged = state.language != m_settings.getLanguage(),
         .alwaysOnTop     = state.alwaysOnTop,
         .showFps         = state.showFps,
         .showModelInfo   = state.showModelInfo,
         .vsync           = state.vsync};

      persist(state);
      m_integration.applyFileTypes(state.fileTypesRegistered);
      m_integration.applyConvertVerb(state.convertVerbRegistered);
      return result;
   }
};

// -----------------------------------------------------------------------------
// OSettingsPresenter Implementation
// -----------------------------------------------------------------------------
OSettingsPresenter::OSettingsPresenter(IAyzitSettings& settings,
                                       IShellIntegration& integration) :
   m_pImpl {std::make_unique<Impl>(settings, integration)}
{}
// -----------------------------------------------------------------------------
OSettingsPresenter::~OSettingsPresenter() noexcept = default;
// -----------------------------------------------------------------------------
const std::wstring& OSettingsPresenter::getName(void) const
{
   return m_pImpl->m_identity.name();
}
// -----------------------------------------------------------------------------
void OSettingsPresenter::setName(const std::wstring& name)
{
   m_pImpl->m_identity.setName(name);
}
// -----------------------------------------------------------------------------
std::uint64_t OSettingsPresenter::getId(void) const
{
   return m_pImpl->m_identity.id();
}
// -----------------------------------------------------------------------------
SettingsState OSettingsPresenter::currentState(void) const
{
   return m_pImpl->currentState();
}
// -----------------------------------------------------------------------------
SettingsState OSettingsPresenter::defaultState(void) const
{
   return Impl::defaultState();
}
// -----------------------------------------------------------------------------
SettingsApplyResult OSettingsPresenter::apply(const SettingsState& state)
{
   return m_pImpl->apply(state);
}
// -----------------------------------------------------------------------------
