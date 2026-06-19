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
#include "OAboutDialog.hpp"
#include "framework/Core/Localization/OLocalizationService.hpp"

#include <winrt/Windows.UI.h>
#include <wil/resource.h>

#include <cstdint>
#include <functional>
#include <iterator>
#include <string>
#include <string_view>

using namespace ayzit::GUI::About;
using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Media;
using namespace winrt::Microsoft::UI::Xaml::Media::Imaging;

using anka::Core::Localization::OLocalizationService;

// -----------------------------------------------------------------------------
// View vocabulary — the navy "Gece Mavisi" palette and the small builders the
// dialog is composed from, mirroring the Options modal so both surfaces read as
// one family: ice text, steel-blue dim, ice-cyan accent over a midnight surface.
// -----------------------------------------------------------------------------
namespace
{
   constexpr wchar_t k_titleFont[] {L"Georgia"};
   constexpr wchar_t k_bodyFont[]  {L"Segoe UI"};
   constexpr wchar_t k_styleKey[]  {L"AyzitPanelDialogStyle"};

   // The brand emblem, addressed by its scale-blind base name so the resource
   // resolver picks the right variant (same path the package manifest uses).
   constexpr wchar_t k_logoUri[] {L"ms-appx:///Assets/Square150x150Logo.png"};

   Windows::UI::Color rgba(std::uint8_t a, std::uint8_t r, std::uint8_t g, std::uint8_t b)
   {
      return Windows::UI::Color {a, r, g, b};
   }

   Windows::UI::Color ice(void)   { return rgba(255, 0xE6, 0xEE, 0xF8); }
   Windows::UI::Color steel(void) { return rgba(255, 0x9D, 0xB2, 0xCC); }
   Windows::UI::Color cyan(void)  { return rgba(255, 0x5F, 0xD0, 0xE6); }

   TextBlock makeTitle(const std::wstring& caption)
   {
      TextBlock title;
      title.Text(hstring {caption});
      title.FontFamily(FontFamily {k_titleFont});
      title.FontSize(16);
      title.CharacterSpacing(180);
      title.Foreground(SolidColorBrush {cyan()});
      return title;
   }

   // The emblem, scaled down from the 300px package logo so it stays crisp; the
   // round-cornered art carries its own transparent margin, so no clip is needed.
   Image makeLogo(void)
   {
      BitmapImage source;
      source.UriSource(Windows::Foundation::Uri {k_logoUri});

      Image logo;
      logo.Source(source);
      logo.Width(104);
      logo.Height(104);
      logo.Stretch(Stretch::Uniform);
      logo.HorizontalAlignment(HorizontalAlignment::Center);
      return logo;
   }

   TextBlock makeWordmark(const std::wstring& caption)
   {
      TextBlock mark;
      mark.Text(hstring {caption});
      mark.FontFamily(FontFamily {k_titleFont});
      mark.FontSize(30);
      mark.CharacterSpacing(120);
      mark.Foreground(SolidColorBrush {cyan()});
      mark.HorizontalAlignment(HorizontalAlignment::Center);
      return mark;
   }

   TextBlock makeTagline(const std::wstring& caption)
   {
      TextBlock line;
      line.Text(hstring {caption});
      line.FontFamily(FontFamily {k_bodyFont});
      line.FontSize(12);
      line.CharacterSpacing(140);
      line.Foreground(SolidColorBrush {steel()});
      line.HorizontalAlignment(HorizontalAlignment::Center);
      return line;
   }

   TextBlock makeDescription(const std::wstring& caption)
   {
      TextBlock body;
      body.Text(hstring {caption});
      body.FontFamily(FontFamily {k_bodyFont});
      body.FontSize(13);
      body.Foreground(SolidColorBrush {ice()});
      body.TextWrapping(TextWrapping::WrapWholeWords);
      body.TextAlignment(TextAlignment::Center);
      body.MaxWidth(360);
      return body;
   }

   TextBlock makeMetaLine(const std::wstring& caption, double size)
   {
      TextBlock line;
      line.Text(hstring {caption});
      line.FontFamily(FontFamily {k_bodyFont});
      line.FontSize(size);
      line.Foreground(SolidColorBrush {steel()});
      line.HorizontalAlignment(HorizontalAlignment::Center);
      return line;
   }

   // A faint steel hairline that sets the version/copyright apart from the blurb.
   Border makeHairline(void)
   {
      Border line;
      line.Height(1);
      line.Width(220);
      line.Background(SolidColorBrush {rgba(0x40, 0x9D, 0xB2, 0xCC)});
      line.HorizontalAlignment(HorizontalAlignment::Center);
      return line;
   }

   // Emblem + wordmark + tagline, stacked tight as one identity block.
   StackPanel makeIdentity(const OLocalizationService& loc)
   {
      StackPanel identity;
      identity.Spacing(10);
      identity.HorizontalAlignment(HorizontalAlignment::Center);
      identity.Children().Append(makeLogo());
      identity.Children().Append(makeWordmark(loc.text(L"AboutAppName")));
      identity.Children().Append(makeTagline(loc.text(L"AboutTagline")));
      return identity;
   }

   StackPanel makeMeta(const OLocalizationService& loc)
   {
      StackPanel meta;
      meta.Spacing(3);
      meta.HorizontalAlignment(HorizontalAlignment::Center);
      meta.Children().Append(makeMetaLine(loc.text(L"AboutVersion"), 12));
      meta.Children().Append(makeMetaLine(loc.text(L"AboutCopyright"), 11));
      return meta;
   }

   StackPanel makeContent(const OLocalizationService& loc)
   {
      StackPanel content;
      content.Spacing(16);
      content.MinWidth(360);
      content.HorizontalAlignment(HorizontalAlignment::Center);
      content.Children().Append(makeIdentity(loc));
      content.Children().Append(makeDescription(loc.text(L"AboutDescription")));
      content.Children().Append(makeHairline());
      content.Children().Append(makeMeta(loc));
      return content;
   }

   void configureButtons(const ContentDialog& dialog, const OLocalizationService& loc)
   {
      dialog.PrimaryButtonText(hstring {loc.text(L"AboutSourceCode")});
      dialog.SecondaryButtonText(hstring {loc.text(L"AboutHomepage")});
      dialog.CloseButtonText(hstring {loc.text(L"CommonClose")});
      dialog.DefaultButton(ContentDialogButton::Primary);
   }

   // The app ContentDialog style, looked up the same way the dialog service does
   // it; a missing key silently falls back to stock chrome.
   void applyStyle(const ContentDialog& dialog)
   {
      auto resources {Application::Current().Resources()};
      auto key {box_value(hstring {k_styleKey})};
      if (resources.HasKey(key))
         dialog.Style(resources.Lookup(key).as<Style>());
   }

   // One re-themed color: a theme-resource key and its ARGB.
   struct BrushSpec
   {
      std::wstring_view key;
      std::uint8_t a, r, g, b;
   };

   // The modal's chrome: navy surface, cool border, ice text, navy dimming —
   // overridden on the dialog instance because the ContentDialog template binds
   // these through theme-resource keys, not Style setters. Same tokens the
   // Options modal applies, so the two dialogs sit on an identical surface.
   constexpr BrushSpec k_frameBrushes[] {
      {L"ContentDialogBackground",  255,  0x0E, 0x17, 0x26},
      {L"ContentDialogForeground",  255,  0xE6, 0xEE, 0xF8},
      {L"ContentDialogBorderBrush", 0xB0, 0xC2, 0xE0, 0xFF},
      {L"ContentDialogSmokeFill",   0xD9, 0x07, 0x0D, 0x1A}};

   void applyBrushes(const ResourceDictionary& dict, const BrushSpec* specs, std::size_t count)
   {
      for (std::size_t i = 0; i < count; ++i)
         dict.Insert(box_value(hstring {specs[i].key}),
                     SolidColorBrush {rgba(specs[i].a, specs[i].r, specs[i].g, specs[i].b)});
   }

   // Scope the navy overrides to this dialog: its own Resources are in scope for
   // the whole template + content subtree, so the frame matches without
   // disturbing any other dialog or the rest of the app.
   void applyPanelBrushes(const ContentDialog& dialog)
   {
      const ResourceDictionary res {dialog.Resources()};
      applyBrushes(res, k_frameBrushes, std::size(k_frameBrushes));
   }
}

// -----------------------------------------------------------------------------
// OAboutDialog::Impl Definition
// -----------------------------------------------------------------------------
struct OAboutDialog::Impl
{
   // One dialog at a time: ShowAsync throws if a second overlay opens, so
   // re-entrant show() calls are ignored while this is true.
   bool m_active {false};

   static ContentDialog makeDialog(const XamlRoot& host)
   {
      const OLocalizationService& loc {OLocalizationService::getInstance()};

      ContentDialog dialog;
      dialog.XamlRoot(host);
      dialog.RequestedTheme(ElementTheme::Dark);
      dialog.Title(makeTitle(loc.text(L"AboutTitle")));
      dialog.Content(makeContent(loc));
      configureButtons(dialog, loc);
      applyStyle(dialog);
      applyPanelBrushes(dialog);
      return dialog;
   }

   // The button the user closed with maps to its outward action; everything else
   // (Close, Esc, away-click) is a plain dismissal with no action.
   static std::function<void()> chosenAction(ContentDialogResult result, const Callbacks& callbacks)
   {
      if (result == ContentDialogResult::Primary)
         return callbacks.onSourceCode;

      if (result == ContentDialogResult::Secondary)
         return callbacks.onHomepage;

      return {};
   }

   // By-value parameters keep host and callbacks alive across the suspension; the
   // Impl itself is kept alive by the window that owns the dialog object.
   fire_and_forget run(XamlRoot host, Callbacks callbacks)
   {
      m_active = true;
      auto clearGuard {wil::scope_exit([this] { m_active = false; })};

      ContentDialog dialog {makeDialog(host)};
      const ContentDialogResult result {co_await dialog.ShowAsync()};

      const std::function<void()> action {chosenAction(result, callbacks)};
      if (!action)
         co_return;

      // Let this dialog fully close before the action runs: a failed link opens
      // an error dialog, and WinUI allows only one ContentDialog per XamlRoot.
      co_await wil::resume_foreground(dialog.DispatcherQueue());
      action();
   }
};

// -----------------------------------------------------------------------------
// OAboutDialog Implementation
// -----------------------------------------------------------------------------
OAboutDialog::OAboutDialog() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OAboutDialog::~OAboutDialog() noexcept = default;
// -----------------------------------------------------------------------------
void OAboutDialog::show(const winrt::Microsoft::UI::Xaml::XamlRoot& host, const Callbacks& callbacks)
{
   if (m_pImpl->m_active)
      return;

   m_pImpl->run(host, callbacks);
}
// -----------------------------------------------------------------------------
