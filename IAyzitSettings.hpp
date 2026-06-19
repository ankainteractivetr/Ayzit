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

#ifndef AYZIT_SETTINGS_IAYZITSETTINGS_HPP
#define AYZIT_SETTINGS_IAYZITSETTINGS_HPP

#include "Language.hpp"
#include "framework/Core/Object/IObject.hpp"

#include <optional>
#include <string>

namespace ayzit
{
   namespace Settings
   {
      /*
      *
      * Abstract Ayzit Settings Interface
      *
      * The persisted, typed view over Ayzit's settings.ini: the main-window
      * placement (restored on launch, saved on close), the user-facing options the
      * settings dialog edits (language, always-on-top, shell registration, the HUD
      * and vsync toggles), the on-viewport control state, and the directories and
      * conversion choices remembered across runs.
      *
      */
      class IAyzitSettings : public anka::Core::Object::IObject
      {
         public:

            virtual ~IAyzitSettings() noexcept override = default;

            //
            // Load / Save
            //

            virtual bool load(void) = 0;

            virtual bool save(void) = 0;

            // Restore every setting to the same factory defaults a first-run ini
            // is seeded with, then persist them, so a reset and a fresh install
            // agree on a single source of truth.
            virtual void resetToDefaults(void) = 0;

            //
            // MainWindow placement — stored as [MainWindow] pos_x / pos_y /
            // client_width / client_height in the ini.
            //

            virtual int  getMainWindowPosX(void) const = 0;
            virtual void setMainWindowPosX(int value) = 0;

            virtual int  getMainWindowPosY(void) const = 0;
            virtual void setMainWindowPosY(int value) = 0;

            virtual int  getMainWindowClientWidth(void) const = 0;
            virtual void setMainWindowClientWidth(int value) = 0;

            virtual int  getMainWindowClientHeight(void) const = 0;
            virtual void setMainWindowClientHeight(int value) = 0;

            //
            // Options — the user-facing preferences the settings dialog edits.
            // Stored as [General] language plus [MainWindow]/[Shell]/[Viewport]
            // flags in the ini. Booleans are "0"/"1"; an absent or mangled value
            // falls back to the documented default.
            //

            // The forced UI language, or empty to follow the OS display language.
            virtual std::optional<ayzit::Localization::Language> getLanguage(void) const = 0;
            virtual void setLanguage(std::optional<ayzit::Localization::Language> language) = 0;

            // Keep the window above every other window (default off).
            virtual bool isAlwaysOnTopEnabled(void) const = 0;
            virtual void setAlwaysOnTopEnabled(bool enabled) = 0;

            // List Ayzit under "Open with" for the supported 3D formats (default on).
            virtual bool isFileTypesRegistrationEnabled(void) const = 0;
            virtual void setFileTypesRegistrationEnabled(bool enabled) = 0;

            // Add the "Convert with Ayzit" context-menu verb (default on).
            virtual bool isConvertVerbRegistrationEnabled(void) const = 0;
            virtual void setConvertVerbRegistrationEnabled(bool enabled) = 0;

            // Draw the frames-per-second readout on the viewport HUD (default on).
            virtual bool isShowFpsEnabled(void) const = 0;
            virtual void setShowFpsEnabled(bool enabled) = 0;

            // Draw the loaded-model info block on the viewport HUD (default on).
            virtual bool isShowModelInfoEnabled(void) const = 0;
            virtual void setShowModelInfoEnabled(bool enabled) = 0;

            // Cap the viewport to the display refresh (vertical sync). Off by default,
            // so the renderer draws as many frames per second as the GPU allows.
            virtual bool isVsyncEnabled(void) const = 0;
            virtual void setVsyncEnabled(bool enabled) = 0;

            //
            // Viewport controls — the on-viewport Direct2D menu's persisted state,
            // stored as [Viewport] flags + small enum ints. An absent or mangled
            // value falls back to the documented default.
            //

            // Paint the ground grid (which also catches the model's shadow) (default on).
            virtual bool isShowGridEnabled(void) const = 0;
            virtual void setShowGridEnabled(bool enabled) = 0;

            // Paint the environment skybox behind the model (default on).
            virtual bool isShowSkyboxEnabled(void) const = 0;
            virtual void setShowSkyboxEnabled(bool enabled) = 0;

            // The active camera view: 0 Perspective, 1 Top, 2 Back, 3 Left, 4 Right,
            // 5 Bottom (the on-viewport View menu order). Default 0 (Perspective).
            virtual int  getViewPreset(void) const = 0;
            virtual void setViewPreset(int preset) = 0;

            // The model shading: 0 Lit, 1 Unlit, 2 Lighting-Only. Default 0 (Lit).
            virtual int  getShadingMode(void) const = 0;
            virtual void setShadingMode(int mode) = 0;

            // The model fill: 0 Solid, 1 Wireframe, 2 Point. Default 0 (Solid).
            virtual int  getFillMode(void) const = 0;
            virtual void setFillMode(int mode) = 0;

            //
            // Remembered directories — not user toggles, but recorded as the user
            // works so the next dialog opens where they left off.
            //

            // Where the Open dialog starts: the folder the last model came from,
            // empty until the first open. Stored as [Files] last_open_dir.
            virtual std::wstring getLastOpenDirectory(void) const = 0;
            virtual void         setLastOpenDirectory(const std::wstring& directory) = 0;

            // Where converted models are written (default: Desktop), remembered
            // across runs. Stored as [Conversion] output_dir.
            virtual std::wstring getConvertOutputDirectory(void) const = 0;
            virtual void         setConvertOutputDirectory(const std::wstring& directory) = 0;

            // The export format last chosen in the Convert window, as an Assimp
            // export id (default "fbx"). Stored as [Conversion] format.
            virtual std::wstring getConvertFormat(void) const = 0;
            virtual void         setConvertFormat(const std::wstring& formatId) = 0;

            // Inline texture images into the converted file where the format
            // allows it (default on). Stored as [Conversion] embed_textures.
            virtual bool isConvertEmbedTexturesEnabled(void) const = 0;
            virtual void setConvertEmbedTexturesEnabled(bool enabled) = 0;
      };
   }
}

#endif // AYZIT_SETTINGS_IAYZITSETTINGS_HPP
