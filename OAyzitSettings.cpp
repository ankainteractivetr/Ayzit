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
#include "OAyzitSettings.hpp"
#include "AyzitPaths.hpp"
#include "framework/Core/Settings/OProgramSettings.hpp"
#include "framework/Core/IO/Folder/KnownFolders.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

using namespace ayzit::Settings;
using anka::Core::Settings::OProgramSettings;
using ayzit::Localization::Language;

// -----------------------------------------------------------------------------
// Factory defaults — the values a missing or first-run ini is seeded with, kept
// in one place so the member fallbacks and the on-disk defaults agree. A 1280x720
// window centered-ish on a common desktop.
// -----------------------------------------------------------------------------
namespace
{
   constexpr int k_defaultPosX         {340};
   constexpr int k_defaultPosY         {200};
   constexpr int k_defaultClientWidth  {1280};
   constexpr int k_defaultClientHeight {720};

   // Option defaults, per the product spec: follow the OS language, not topmost,
   // both shell footprints registered, both HUD overlays shown, vsync off.
   constexpr bool k_defaultAlwaysOnTop          {false};
   constexpr bool k_defaultFileTypesRegistered  {true};
   constexpr bool k_defaultConvertVerbRegistered {true};
   constexpr bool k_defaultShowFps              {true};
   constexpr bool k_defaultShowModelInfo        {true};
   constexpr bool k_defaultVsync                {false};

   // Viewport-control defaults: grid + skybox on, perspective view, lit + solid -- the
   // neutral DCC starting point the on-viewport menu opens in.
   constexpr bool k_defaultShowGrid    {true};
   constexpr bool k_defaultShowSkybox  {true};
   constexpr int  k_defaultViewPreset  {0};   // 0 = Perspective
   constexpr int  k_defaultShadingMode {0};   // 0 = Lit
   constexpr int  k_defaultFillMode    {0};   // 0 = Solid

   // The Open dialog starts wherever the last model came from; empty until then,
   // so the first open uses the dialog's own default location.
   const std::wstring k_defaultLastOpenDir {};

   // Conversions default to the Desktop, mirroring the user's other tools. Falls
   // back to the always-resolvable user-data directory when the shell can't give
   // us the Desktop, so this NEVER returns empty — output_dir then stays a valid
   // non-empty key, which healMissingKeys relies on as its migration sentinel.
   std::wstring defaultConvertOutputDir(void)
   {
      const std::wstring desktop {anka::Core::IO::KnownFolders::desktop().wstring()};
      return desktop.empty() ? ayzit::Paths::userDataDirectory().wstring() : desktop;
   }

   // The Convert window opens on binary FBX by default: a single self-contained
   // file that carries materials, skeleton and animation and embeds its textures.
   // A non-empty default, so it doubles as healMissingKeys' migration sentinel.
   const std::wstring k_defaultConvertFormat {L"fbx"};
   constexpr bool     k_defaultConvertEmbedTextures {true};

   std::wstring nonEmptyOr(std::wstring value, const std::wstring& fallback)
   {
      return value.empty() ? fallback : value;
   }
}

// -----------------------------------------------------------------------------
// OAyzitSettings::Impl Definition
// -----------------------------------------------------------------------------
struct OAyzitSettings::Impl
{
   OProgramSettings m_settings;

   int m_mainWindowPosX         {k_defaultPosX};
   int m_mainWindowPosY         {k_defaultPosY};
   int m_mainWindowClientWidth  {k_defaultClientWidth};
   int m_mainWindowClientHeight {k_defaultClientHeight};

   std::optional<Language> m_languagePref {std::nullopt};

   bool m_alwaysOnTop           {k_defaultAlwaysOnTop};
   bool m_fileTypesRegistered   {k_defaultFileTypesRegistered};
   bool m_convertVerbRegistered {k_defaultConvertVerbRegistered};
   bool m_showFps               {k_defaultShowFps};
   bool m_showModelInfo         {k_defaultShowModelInfo};
   bool m_vsync                 {k_defaultVsync};

   bool m_showGrid              {k_defaultShowGrid};
   bool m_showSkybox            {k_defaultShowSkybox};
   int  m_viewPreset            {k_defaultViewPreset};
   int  m_shadingMode           {k_defaultShadingMode};
   int  m_fillMode              {k_defaultFillMode};

   std::wstring m_lastOpenDir       {k_defaultLastOpenDir};
   std::wstring m_convertOutputDir  {defaultConvertOutputDir()};   // Desktop by default
   std::wstring m_convertFormat     {k_defaultConvertFormat};      // "fbx" by default
   bool         m_convertEmbedTextures {k_defaultConvertEmbedTextures};

   Impl() :
      m_settings {}
   {}

   Impl(const std::wstring& objectName,
        const std::filesystem::path& settingsPath) :
      m_settings {objectName, settingsPath}
   {}

   // The whole text has to be a number. std::stoi alone stops at the first foreign
   // character, so a mangled "12abc" or "3.7" would pass as 12 or 3.
   static int parseValue(const std::wstring& text, int fallback)
   {
      if (text.empty())
         return fallback;

      try {
         std::size_t parsed {0};
         const int   value {std::stoi(text, &parsed)};
         return parsed == text.size() ? value : fallback;
      } catch (...) {
         return fallback;
      }
   }

   // [General] language: "0" -> Turkish, "1" -> English, anything else (incl.
   // absent) -> empty, meaning "no choice saved, fall back to the OS language".
   static std::optional<Language> parseLanguage(const std::wstring& text)
   {
      if (text == L"0") return Language::Turkish;
      if (text == L"1") return Language::English;
      return std::nullopt;
   }

   // The ini token for a language choice: 0 / 1 mirror parseLanguage, empty
   // means "no choice saved, follow the OS".
   static std::wstring languageToken(std::optional<Language> language)
   {
      if (!language)
         return L"";

      return *language == Language::Turkish ? L"0" : L"1";
   }

   // Boolean keys: "0" / "1" are honored, anything else (incl. absent) is the
   // given default — a hand-mangled ini never flips a setting silently.
   static bool parseFlag(const std::wstring& text, bool fallback)
   {
      if (text == L"0") return false;
      if (text == L"1") return true;
      return fallback;
   }

   void applyDefaults(void)
   {
      m_settings.setValue(L"General",    L"language",            languageToken(m_languagePref));
      m_settings.setValue(L"MainWindow", L"pos_x",               std::to_wstring(m_mainWindowPosX));
      m_settings.setValue(L"MainWindow", L"pos_y",               std::to_wstring(m_mainWindowPosY));
      m_settings.setValue(L"MainWindow", L"client_width",        std::to_wstring(m_mainWindowClientWidth));
      m_settings.setValue(L"MainWindow", L"client_height",       std::to_wstring(m_mainWindowClientHeight));
      m_settings.setValue(L"MainWindow", L"always_on_top",       m_alwaysOnTop ? L"1" : L"0");
      m_settings.setValue(L"Shell",      L"register_file_types", m_fileTypesRegistered ? L"1" : L"0");
      m_settings.setValue(L"Shell",      L"convert_context_menu", m_convertVerbRegistered ? L"1" : L"0");
      m_settings.setValue(L"Viewport",   L"show_fps",            m_showFps ? L"1" : L"0");
      m_settings.setValue(L"Viewport",   L"show_model_info",     m_showModelInfo ? L"1" : L"0");
      m_settings.setValue(L"Viewport",   L"vsync",               m_vsync ? L"1" : L"0");
      m_settings.setValue(L"Viewport",   L"show_grid",           m_showGrid ? L"1" : L"0");
      m_settings.setValue(L"Viewport",   L"show_skybox",         m_showSkybox ? L"1" : L"0");
      m_settings.setValue(L"Viewport",   L"view_preset",         std::to_wstring(m_viewPreset));
      m_settings.setValue(L"Viewport",   L"shading_mode",        std::to_wstring(m_shadingMode));
      m_settings.setValue(L"Viewport",   L"fill_mode",           std::to_wstring(m_fillMode));
      m_settings.setValue(L"Files",      L"last_open_dir",       m_lastOpenDir);
      m_settings.setValue(L"Conversion", L"output_dir",          m_convertOutputDir);
      m_settings.setValue(L"Conversion", L"format",              m_convertFormat);
      m_settings.setValue(L"Conversion", L"embed_textures",      m_convertEmbedTextures ? L"1" : L"0");
   }

   void readWindowBounds(void)
   {
      m_mainWindowPosX         = parseValue(m_settings.getValue(L"MainWindow", L"pos_x"),         k_defaultPosX);
      m_mainWindowPosY         = parseValue(m_settings.getValue(L"MainWindow", L"pos_y"),         k_defaultPosY);
      m_mainWindowClientWidth  = parseValue(m_settings.getValue(L"MainWindow", L"client_width"),  k_defaultClientWidth);
      m_mainWindowClientHeight = parseValue(m_settings.getValue(L"MainWindow", L"client_height"), k_defaultClientHeight);
   }

   void readPreferences(void)
   {
      m_languagePref           = parseLanguage(m_settings.getValue(L"General", L"language"));
      m_alwaysOnTop            = parseFlag(m_settings.getValue(L"MainWindow", L"always_on_top"),       k_defaultAlwaysOnTop);
      m_fileTypesRegistered    = parseFlag(m_settings.getValue(L"Shell", L"register_file_types"),      k_defaultFileTypesRegistered);
      m_convertVerbRegistered  = parseFlag(m_settings.getValue(L"Shell", L"convert_context_menu"),     k_defaultConvertVerbRegistered);
      m_showFps                = parseFlag(m_settings.getValue(L"Viewport", L"show_fps"),              k_defaultShowFps);
      m_showModelInfo          = parseFlag(m_settings.getValue(L"Viewport", L"show_model_info"),       k_defaultShowModelInfo);
      m_vsync                  = parseFlag(m_settings.getValue(L"Viewport", L"vsync"),                 k_defaultVsync);
      m_showGrid               = parseFlag(m_settings.getValue(L"Viewport", L"show_grid"),             k_defaultShowGrid);
      m_showSkybox             = parseFlag(m_settings.getValue(L"Viewport", L"show_skybox"),           k_defaultShowSkybox);
      m_viewPreset             = parseValue(m_settings.getValue(L"Viewport", L"view_preset"),          k_defaultViewPreset);
      m_shadingMode            = parseValue(m_settings.getValue(L"Viewport", L"shading_mode"),         k_defaultShadingMode);
      m_fillMode               = parseValue(m_settings.getValue(L"Viewport", L"fill_mode"),            k_defaultFillMode);

      m_lastOpenDir            = m_settings.getValue(L"Files", L"last_open_dir");   // empty is valid (no last dir)
      m_convertOutputDir       = nonEmptyOr(m_settings.getValue(L"Conversion", L"output_dir"), defaultConvertOutputDir());
      m_convertFormat          = nonEmptyOr(m_settings.getValue(L"Conversion", L"format"), k_defaultConvertFormat);
      m_convertEmbedTextures   = parseFlag(m_settings.getValue(L"Conversion", L"embed_textures"), k_defaultConvertEmbedTextures);
   }

   // A missing/unreadable ini (first run, or hand-deleted): keep the built-in
   // defaults in memory and write a complete default file back, so the user
   // always finds one to edit. A failed write is not fatal.
   bool regenerateDefaults(void)
   {
      applyDefaults();
      m_settings.save();
      return true;
   }

   // The ini layer creates a missing file as an empty one and loads it
   // successfully, so a hand-deleted ini surfaces as missing keys, not a failed
   // load. Writing the already-parsed values back fills every gap a hand-edit
   // (or an older file from before a feature landed) left, while keeping each
   // value the user did set. Two sentinels: pos_x for a first-run/empty file, and
   // the LATEST-added non-empty-default key (Conversion/embed_textures) so a file
   // written by an earlier version is migrated once — both seeded without
   // disturbing the window bounds and choices already on disk.
   void healMissingKeys(void)
   {
      if (!m_settings.getValue(L"MainWindow", L"pos_x").empty()
       && !m_settings.getValue(L"Conversion", L"embed_textures").empty())
         return;

      applyDefaults();
      m_settings.save();
   }

   bool loadSettings(void)
   {
      if (!m_settings.load())
         return regenerateDefaults();

      readWindowBounds();
      readPreferences();
      healMissingKeys();
      return true;
   }

   void resetToDefaults(void)
   {
      m_languagePref           = std::nullopt;
      m_mainWindowPosX         = k_defaultPosX;
      m_mainWindowPosY         = k_defaultPosY;
      m_mainWindowClientWidth  = k_defaultClientWidth;
      m_mainWindowClientHeight = k_defaultClientHeight;
      m_alwaysOnTop            = k_defaultAlwaysOnTop;
      m_fileTypesRegistered    = k_defaultFileTypesRegistered;
      m_convertVerbRegistered  = k_defaultConvertVerbRegistered;
      m_showFps                = k_defaultShowFps;
      m_showModelInfo          = k_defaultShowModelInfo;
      m_vsync                  = k_defaultVsync;
      m_showGrid               = k_defaultShowGrid;
      m_showSkybox             = k_defaultShowSkybox;
      m_viewPreset             = k_defaultViewPreset;
      m_shadingMode            = k_defaultShadingMode;
      m_fillMode               = k_defaultFillMode;
      m_lastOpenDir            = k_defaultLastOpenDir;
      m_convertOutputDir       = defaultConvertOutputDir();
      m_convertFormat          = k_defaultConvertFormat;
      m_convertEmbedTextures   = k_defaultConvertEmbedTextures;

      applyDefaults();
      m_settings.save();
   }
};

// -----------------------------------------------------------------------------
// OAyzitSettings Implementation
// -----------------------------------------------------------------------------
OAyzitSettings::OAyzitSettings() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OAyzitSettings::OAyzitSettings(const std::wstring& objectName,
                               const std::filesystem::path& settingsPath) :
   m_pImpl {std::make_unique<Impl>(objectName, settingsPath)}
{}
// -----------------------------------------------------------------------------
OAyzitSettings::~OAyzitSettings() noexcept = default;
// -----------------------------------------------------------------------------
const std::wstring& OAyzitSettings::getName(void) const
{
   return m_pImpl->m_settings.getName();
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setName(const std::wstring& name)
{
   m_pImpl->m_settings.setName(name);
}
// -----------------------------------------------------------------------------
std::uint64_t OAyzitSettings::getId(void) const
{
   return m_pImpl->m_settings.getId();
}
// -----------------------------------------------------------------------------
bool OAyzitSettings::load(void)
{
   return m_pImpl->loadSettings();
}
// -----------------------------------------------------------------------------
bool OAyzitSettings::save(void)
{
   return m_pImpl->m_settings.save();
}
// -----------------------------------------------------------------------------
void OAyzitSettings::resetToDefaults(void)
{
   m_pImpl->resetToDefaults();
}
// -----------------------------------------------------------------------------
int OAyzitSettings::getMainWindowPosX(void) const
{
   return m_pImpl->m_mainWindowPosX;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setMainWindowPosX(int value)
{
   m_pImpl->m_mainWindowPosX = value;
   m_pImpl->m_settings.setValue(L"MainWindow", L"pos_x", std::to_wstring(value));
}
// -----------------------------------------------------------------------------
int OAyzitSettings::getMainWindowPosY(void) const
{
   return m_pImpl->m_mainWindowPosY;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setMainWindowPosY(int value)
{
   m_pImpl->m_mainWindowPosY = value;
   m_pImpl->m_settings.setValue(L"MainWindow", L"pos_y", std::to_wstring(value));
}
// -----------------------------------------------------------------------------
int OAyzitSettings::getMainWindowClientWidth(void) const
{
   return m_pImpl->m_mainWindowClientWidth;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setMainWindowClientWidth(int value)
{
   m_pImpl->m_mainWindowClientWidth = value;
   m_pImpl->m_settings.setValue(L"MainWindow", L"client_width", std::to_wstring(value));
}
// -----------------------------------------------------------------------------
int OAyzitSettings::getMainWindowClientHeight(void) const
{
   return m_pImpl->m_mainWindowClientHeight;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setMainWindowClientHeight(int value)
{
   m_pImpl->m_mainWindowClientHeight = value;
   m_pImpl->m_settings.setValue(L"MainWindow", L"client_height", std::to_wstring(value));
}
// -----------------------------------------------------------------------------
std::optional<Language> OAyzitSettings::getLanguage(void) const
{
   return m_pImpl->m_languagePref;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setLanguage(std::optional<Language> language)
{
   m_pImpl->m_languagePref = language;
   m_pImpl->m_settings.setValue(L"General", L"language", Impl::languageToken(language));
}
// -----------------------------------------------------------------------------
bool OAyzitSettings::isAlwaysOnTopEnabled(void) const
{
   return m_pImpl->m_alwaysOnTop;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setAlwaysOnTopEnabled(bool enabled)
{
   m_pImpl->m_alwaysOnTop = enabled;
   m_pImpl->m_settings.setValue(L"MainWindow", L"always_on_top", enabled ? L"1" : L"0");
}
// -----------------------------------------------------------------------------
bool OAyzitSettings::isFileTypesRegistrationEnabled(void) const
{
   return m_pImpl->m_fileTypesRegistered;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setFileTypesRegistrationEnabled(bool enabled)
{
   m_pImpl->m_fileTypesRegistered = enabled;
   m_pImpl->m_settings.setValue(L"Shell", L"register_file_types", enabled ? L"1" : L"0");
}
// -----------------------------------------------------------------------------
bool OAyzitSettings::isConvertVerbRegistrationEnabled(void) const
{
   return m_pImpl->m_convertVerbRegistered;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setConvertVerbRegistrationEnabled(bool enabled)
{
   m_pImpl->m_convertVerbRegistered = enabled;
   m_pImpl->m_settings.setValue(L"Shell", L"convert_context_menu", enabled ? L"1" : L"0");
}
// -----------------------------------------------------------------------------
bool OAyzitSettings::isShowFpsEnabled(void) const
{
   return m_pImpl->m_showFps;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setShowFpsEnabled(bool enabled)
{
   m_pImpl->m_showFps = enabled;
   m_pImpl->m_settings.setValue(L"Viewport", L"show_fps", enabled ? L"1" : L"0");
}
// -----------------------------------------------------------------------------
bool OAyzitSettings::isShowModelInfoEnabled(void) const
{
   return m_pImpl->m_showModelInfo;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setShowModelInfoEnabled(bool enabled)
{
   m_pImpl->m_showModelInfo = enabled;
   m_pImpl->m_settings.setValue(L"Viewport", L"show_model_info", enabled ? L"1" : L"0");
}
// -----------------------------------------------------------------------------
bool OAyzitSettings::isVsyncEnabled(void) const
{
   return m_pImpl->m_vsync;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setVsyncEnabled(bool enabled)
{
   m_pImpl->m_vsync = enabled;
   m_pImpl->m_settings.setValue(L"Viewport", L"vsync", enabled ? L"1" : L"0");
}
// -----------------------------------------------------------------------------
bool OAyzitSettings::isShowGridEnabled(void) const
{
   return m_pImpl->m_showGrid;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setShowGridEnabled(bool enabled)
{
   m_pImpl->m_showGrid = enabled;
   m_pImpl->m_settings.setValue(L"Viewport", L"show_grid", enabled ? L"1" : L"0");
}
// -----------------------------------------------------------------------------
bool OAyzitSettings::isShowSkyboxEnabled(void) const
{
   return m_pImpl->m_showSkybox;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setShowSkyboxEnabled(bool enabled)
{
   m_pImpl->m_showSkybox = enabled;
   m_pImpl->m_settings.setValue(L"Viewport", L"show_skybox", enabled ? L"1" : L"0");
}
// -----------------------------------------------------------------------------
int OAyzitSettings::getViewPreset(void) const
{
   return m_pImpl->m_viewPreset;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setViewPreset(int preset)
{
   m_pImpl->m_viewPreset = preset;
   m_pImpl->m_settings.setValue(L"Viewport", L"view_preset", std::to_wstring(preset));
}
// -----------------------------------------------------------------------------
int OAyzitSettings::getShadingMode(void) const
{
   return m_pImpl->m_shadingMode;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setShadingMode(int mode)
{
   m_pImpl->m_shadingMode = mode;
   m_pImpl->m_settings.setValue(L"Viewport", L"shading_mode", std::to_wstring(mode));
}
// -----------------------------------------------------------------------------
int OAyzitSettings::getFillMode(void) const
{
   return m_pImpl->m_fillMode;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setFillMode(int mode)
{
   m_pImpl->m_fillMode = mode;
   m_pImpl->m_settings.setValue(L"Viewport", L"fill_mode", std::to_wstring(mode));
}
// -----------------------------------------------------------------------------
std::wstring OAyzitSettings::getLastOpenDirectory(void) const
{
   return m_pImpl->m_lastOpenDir;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setLastOpenDirectory(const std::wstring& directory)
{
   m_pImpl->m_lastOpenDir = directory;
   m_pImpl->m_settings.setValue(L"Files", L"last_open_dir", directory);
}
// -----------------------------------------------------------------------------
std::wstring OAyzitSettings::getConvertOutputDirectory(void) const
{
   return m_pImpl->m_convertOutputDir;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setConvertOutputDirectory(const std::wstring& directory)
{
   m_pImpl->m_convertOutputDir = directory;
   m_pImpl->m_settings.setValue(L"Conversion", L"output_dir", directory);
}
// -----------------------------------------------------------------------------
std::wstring OAyzitSettings::getConvertFormat(void) const
{
   return m_pImpl->m_convertFormat;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setConvertFormat(const std::wstring& formatId)
{
   m_pImpl->m_convertFormat = formatId;
   m_pImpl->m_settings.setValue(L"Conversion", L"format", formatId);
}
// -----------------------------------------------------------------------------
bool OAyzitSettings::isConvertEmbedTexturesEnabled(void) const
{
   return m_pImpl->m_convertEmbedTextures;
}
// -----------------------------------------------------------------------------
void OAyzitSettings::setConvertEmbedTexturesEnabled(bool enabled)
{
   m_pImpl->m_convertEmbedTextures = enabled;
   m_pImpl->m_settings.setValue(L"Conversion", L"embed_textures", enabled ? L"1" : L"0");
}
// -----------------------------------------------------------------------------
