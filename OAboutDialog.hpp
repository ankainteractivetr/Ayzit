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

#ifndef AYZIT_GUI_ABOUT_OABOUTDIALOG_HPP
#define AYZIT_GUI_ABOUT_OABOUTDIALOG_HPP

#include <winrt/Microsoft.UI.Xaml.h>

#include <functional>
#include <memory>

namespace ayzit::GUI::About
{
   /*
   *
   * Concrete OAboutDialog Class (presentation surface)
   *
   * The About modal: a code-composed ContentDialog that presents the app's
   * identity — emblem, wordmark, tagline, version — over the same midnight-navy
   * "Gece Mavisi" surface as the Options modal, so both read as one family.
   * Strictly a view: the two outward actions it offers (open the source
   * repository, open the homepage) arrive as injected callbacks (Command), so it
   * never knows a URL or what "open" means.
   *
   */
   class OAboutDialog final
   {
      public:

         struct Callbacks
         {
            // Runs when the user picks the primary "Source Code" action.
            std::function<void()> onSourceCode;

            // Runs when the user picks the secondary "Homepage" action.
            std::function<void()> onHomepage;
         };

         OAboutDialog();
         OAboutDialog(const OAboutDialog& object) = delete;
         OAboutDialog(OAboutDialog&& object) noexcept = delete;

         ~OAboutDialog() noexcept;

         OAboutDialog& operator=(const OAboutDialog& object) = delete;
         OAboutDialog& operator=(OAboutDialog&& object) noexcept = delete;

         // Build and show the modal over 'host'. Re-entrant calls while it is
         // already on screen are ignored (one About dialog at a time).
         void show(const winrt::Microsoft::UI::Xaml::XamlRoot& host, const Callbacks& callbacks);


      private:

         struct Impl;
         std::unique_ptr<Impl> m_pImpl;
   };
}

#endif // AYZIT_GUI_ABOUT_OABOUTDIALOG_HPP
