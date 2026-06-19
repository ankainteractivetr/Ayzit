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

#ifndef AYZIT_SETTINGS_OAYZITSETTINGS_HPP
#define AYZIT_SETTINGS_OAYZITSETTINGS_HPP

#include "IAyzitSettings.hpp"

#include <filesystem>
#include <memory>
#include <string>

namespace ayzit
{
   namespace Settings
   {
      /*
      *
      * Concrete OAyzitSettings Class
      *
      * A typed facade over the framework's generic ini store: it parses the raw
      * key/value strings into the placement integers the window wants, and seeds
      * a complete default file on first run. The store and the parsed values are
      * hidden behind a pimpl.
      *
      */
      class OAyzitSettings final : public IAyzitSettings
      {
         public:

            OAyzitSettings();
            OAyzitSettings(const std::wstring& objectName,
                           const std::filesystem::path& settingsPath);
            OAyzitSettings(const OAyzitSettings& object) = delete;
            OAyzitSettings(OAyzitSettings&& object) noexcept = delete;

            ~OAyzitSettings() noexcept override;

            OAyzitSettings& operator=(const OAyzitSettings& object) = delete;
            OAyzitSettings& operator=(OAyzitSettings&& object) noexcept = delete;

            //
            // IObject overrides
            //

            const std::wstring& getName(void) const override;
            void                setName(const std::wstring& name) override;

            std::uint64_t getId(void) const override;

            //
            // IAyzitSettings overrides
            //

            bool load(void) override;

            bool save(void) override;

            void resetToDefaults(void) override;

            int  getMainWindowPosX(void) const override;
            void setMainWindowPosX(int value) override;

            int  getMainWindowPosY(void) const override;
            void setMainWindowPosY(int value) override;

            int  getMainWindowClientWidth(void) const override;
            void setMainWindowClientWidth(int value) override;

            int  getMainWindowClientHeight(void) const override;
            void setMainWindowClientHeight(int value) override;

            std::optional<ayzit::Localization::Language> getLanguage(void) const override;
            void setLanguage(std::optional<ayzit::Localization::Language> language) override;

            bool isAlwaysOnTopEnabled(void) const override;
            void setAlwaysOnTopEnabled(bool enabled) override;

            bool isFileTypesRegistrationEnabled(void) const override;
            void setFileTypesRegistrationEnabled(bool enabled) override;

            bool isConvertVerbRegistrationEnabled(void) const override;
            void setConvertVerbRegistrationEnabled(bool enabled) override;

            bool isShowFpsEnabled(void) const override;
            void setShowFpsEnabled(bool enabled) override;

            bool isShowModelInfoEnabled(void) const override;
            void setShowModelInfoEnabled(bool enabled) override;

            bool isVsyncEnabled(void) const override;
            void setVsyncEnabled(bool enabled) override;

            bool isShowGridEnabled(void) const override;
            void setShowGridEnabled(bool enabled) override;

            bool isShowSkyboxEnabled(void) const override;
            void setShowSkyboxEnabled(bool enabled) override;

            int  getViewPreset(void) const override;
            void setViewPreset(int preset) override;

            int  getShadingMode(void) const override;
            void setShadingMode(int mode) override;

            int  getFillMode(void) const override;
            void setFillMode(int mode) override;

            std::wstring getLastOpenDirectory(void) const override;
            void         setLastOpenDirectory(const std::wstring& directory) override;

            std::wstring getConvertOutputDirectory(void) const override;
            void         setConvertOutputDirectory(const std::wstring& directory) override;

            std::wstring getConvertFormat(void) const override;
            void         setConvertFormat(const std::wstring& formatId) override;

            bool isConvertEmbedTexturesEnabled(void) const override;
            void setConvertEmbedTexturesEnabled(bool enabled) override;


         private:

            struct Impl;
            std::unique_ptr<Impl> m_pImpl;
      };
   }
}

#endif // AYZIT_SETTINGS_OAYZITSETTINGS_HPP
