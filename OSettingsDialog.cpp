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
#include "OSettingsDialog.hpp"
#include "framework/Core/Localization/OLocalizationService.hpp"

#include <winrt/Windows.UI.h>

#include <wil/resource.h>

#include <cstdint>
#include <iterator>
#include <optional>

using namespace ayzit::GUI::Settings;
using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Media;

using anka::Core::Localization::OLocalizationService;
using ayzit::Localization::Language;
using ayzit::Settings::ISettingsPresenter;
using ayzit::Settings::SettingsState;

// -----------------------------------------------------------------------------
// View vocabulary — the navy "Gece Mavisi" palette and small builders the dialog
// is composed from, mirroring the dialog service so both surfaces read as one
// family: ice text, steel-blue dim, ice-cyan accent over a midnight surface.
// -----------------------------------------------------------------------------
namespace
{
   constexpr wchar_t k_titleFont[] {L"Georgia"};
   constexpr wchar_t k_bodyFont[]  {L"Segoe UI"};
   constexpr wchar_t k_styleKey[]  {L"AyzitPanelDialogStyle"};

   Windows::UI::Color rgba(std::uint8_t a, std::uint8_t r, std::uint8_t g, std::uint8_t b)
   {
      return Windows::UI::Color {a, r, g, b};
   }

   // The bottom control panel's "Gece Mavisi" tokens, so the modal reads as part
   // of that panel: ice text, steel-blue dim, ice-cyan accent.
   Windows::UI::Color ice(void)   { return rgba(255, 0xE6, 0xEE, 0xF8); }
   Windows::UI::Color steel(void) { return rgba(255, 0x9D, 0xB2, 0xCC); }
   Windows::UI::Color cyan(void)  { return rgba(255, 0x5F, 0xD0, 0xE6); }

   // The language combo's fixed row order: 0 = follow the OS, 1 = Turkish,
   // 2 = English. The two converters below are the only place that knows it.
   int32_t indexOf(std::optional<Language> language)
   {
      if (!language)
         return 0;

      return *language == Language::Turkish ? 1 : 2;
   }

   std::optional<Language> languageAt(int32_t index)
   {
      if (index == 1) return Language::Turkish;
      if (index == 2) return Language::English;
      return std::nullopt;
   }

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

   TextBlock makeSectionHeader(const std::wstring& caption)
   {
      TextBlock header;
      header.Text(hstring {caption});
      header.FontFamily(FontFamily {k_bodyFont});
      header.FontSize(10);
      header.CharacterSpacing(180);
      header.Foreground(SolidColorBrush {steel()});
      return header;
   }

   TextBlock makeRowLabel(const std::wstring& caption)
   {
      TextBlock label;
      label.Text(hstring {caption});
      label.FontFamily(FontFamily {k_bodyFont});
      label.FontSize(13);
      label.Foreground(SolidColorBrush {ice()});
      label.VerticalAlignment(VerticalAlignment::Center);
      label.TextWrapping(TextWrapping::WrapWholeWords);
      return label;
   }

   TextBlock makeHint(const std::wstring& caption)
   {
      TextBlock hint;
      hint.Text(hstring {caption});
      hint.FontFamily(FontFamily {k_bodyFont});
      hint.FontSize(11);
      hint.Foreground(SolidColorBrush {steel()});
      hint.TextWrapping(TextWrapping::WrapWholeWords);
      hint.MaxWidth(400);
      return hint;
   }

   ColumnDefinition starColumn(void)
   {
      ColumnDefinition column;
      column.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
      return column;
   }

   ColumnDefinition autoColumn(void)
   {
      ColumnDefinition column;
      column.Width(GridLengthHelper::Auto());
      return column;
   }

   // One settings row: caption on the left, its control flush right.
   Grid makeRow(const std::wstring& caption, const FrameworkElement& control)
   {
      Grid row;
      row.ColumnDefinitions().Append(starColumn());
      row.ColumnDefinitions().Append(autoColumn());

      TextBlock label {makeRowLabel(caption)};
      Grid::SetColumn(label, 0);
      Grid::SetColumn(control, 1);
      row.Children().Append(label);
      row.Children().Append(control);
      return row;
   }

   void appendItem(const ComboBox& box, const std::wstring& caption)
   {
      ComboBoxItem item;
      item.Content(box_value(hstring {caption}));
      box.Items().Append(item);
   }

   ComboBox makeLanguageBox(void)
   {
      const OLocalizationService& loc {OLocalizationService::getInstance()};

      ComboBox box;
      box.MinWidth(180);
      appendItem(box, loc.text(L"SettingsLangAuto"));
      appendItem(box, loc.text(L"SettingsLangTurkish"));
      appendItem(box, loc.text(L"SettingsLangEnglish"));
      return box;
   }

   ToggleSwitch makeToggle(void)
   {
      ToggleSwitch toggle;
      toggle.OnContent(box_value(hstring {L""}));
      toggle.OffContent(box_value(hstring {L""}));
      toggle.HorizontalAlignment(HorizontalAlignment::Right);
      toggle.MinWidth(0);
      return toggle;
   }

   StackPanel makeSection(const std::wstring& header)
   {
      StackPanel section;
      section.Spacing(10);
      section.Children().Append(makeSectionHeader(header));
      return section;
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

   // One re-themed color: a theme-resource key and its ARGB. Driving the control
   // recolor from data keeps each apply function short and the palette in a table.
   struct BrushSpec
   {
      std::wstring_view key;
      std::uint8_t a, r, g, b;
   };

   // The modal's chrome: navy surface, cool border, ice text, navy dimming —
   // overridden on the dialog instance because the ContentDialog template binds
   // these through theme-resource keys, not Style setters.
   constexpr BrushSpec k_frameBrushes[] {
      {L"ContentDialogBackground",  255,  0x0E, 0x17, 0x26},
      {L"ContentDialogForeground",  255,  0xE6, 0xEE, 0xF8},
      {L"ContentDialogBorderBrush", 0xB0, 0xC2, 0xE0, 0xFF},
      {L"ContentDialogSmokeFill",   0xD9, 0x07, 0x0D, 0x1A}};

   // ToggleSwitch: ice-cyan when on, steel-blue when off — the panel's accent
   // and dim, so the switches stop showing the default Windows accent.
   constexpr BrushSpec k_toggleBrushes[] {
      {L"ToggleSwitchFillOn",                 255, 0x5F, 0xD0, 0xE6},
      {L"ToggleSwitchFillOnPointerOver",      255, 0x76, 0xDA, 0xEF},
      {L"ToggleSwitchFillOnPressed",          255, 0xA9, 0xE3, 0xF0},
      {L"ToggleSwitchStrokeOn",               255, 0x5F, 0xD0, 0xE6},
      {L"ToggleSwitchStrokeOnPointerOver",    255, 0x76, 0xDA, 0xEF},
      {L"ToggleSwitchStrokeOnPressed",        255, 0xA9, 0xE3, 0xF0},
      {L"ToggleSwitchKnobFillOn",             255, 0xF2, 0xFB, 0xFF},
      {L"ToggleSwitchKnobFillOnPointerOver",  255, 0xF2, 0xFB, 0xFF},
      {L"ToggleSwitchKnobFillOnPressed",      255, 0xF2, 0xFB, 0xFF},
      {L"ToggleSwitchFillOff",                255, 0x16, 0x23, 0x38},
      {L"ToggleSwitchFillOffPointerOver",     255, 0x1E, 0x30, 0x50},
      {L"ToggleSwitchStrokeOff",              255, 0x9D, 0xB2, 0xCC},
      {L"ToggleSwitchStrokeOffPointerOver",   255, 0xB6, 0xC8, 0xDE},
      {L"ToggleSwitchKnobFillOff",            255, 0x9D, 0xB2, 0xCC},
      {L"ToggleSwitchKnobFillOffPointerOver", 255, 0xB6, 0xC8, 0xDE}};

   // ComboBox: navy surfaces, ice text, ice-cyan accents (mirrors the transport
   // combos), with a navy dropdown and an azure selection row.
   constexpr BrushSpec k_comboBrushes[] {
      {L"ComboBoxBackground",                        255,  0x16, 0x23, 0x38},
      {L"ComboBoxBackgroundPointerOver",             255,  0x1E, 0x30, 0x50},
      {L"ComboBoxBackgroundPressed",                 255,  0x1E, 0x30, 0x50},
      {L"ComboBoxBackgroundFocused",                 255,  0x1E, 0x30, 0x50},
      {L"ComboBoxForeground",                        255,  0xE6, 0xEE, 0xF8},
      {L"ComboBoxForegroundPointerOver",             255,  0x5F, 0xD0, 0xE6},
      {L"ComboBoxForegroundPressed",                 255,  0x5F, 0xD0, 0xE6},
      {L"ComboBoxBorderBrush",                       0xA6, 0xA6, 0xC8, 0xE0},
      {L"ComboBoxBorderBrushPointerOver",            0xB0, 0xB6, 0xD8, 0xE8},
      {L"ComboBoxBorderBrushPressed",                0xB0, 0xB6, 0xD8, 0xE8},
      {L"ComboBoxDropDownBackground",                245,  0x0E, 0x17, 0x26},
      {L"ComboBoxDropDownForeground",                255,  0xE6, 0xEE, 0xF8},
      {L"ComboBoxItemForeground",                    255,  0xE6, 0xEE, 0xF8},
      {L"ComboBoxItemForegroundPointerOver",         255,  0x5F, 0xD0, 0xE6},
      {L"ComboBoxItemForegroundSelected",            255,  0xF2, 0xFB, 0xFF},
      {L"ComboBoxItemForegroundSelectedPointerOver", 255,  0xF2, 0xFB, 0xFF},
      {L"ComboBoxItemForegroundSelectedPressed",     255,  0xF2, 0xFB, 0xFF},
      {L"ComboBoxItemForegroundSelectedUnfocused",   255,  0xE6, 0xEE, 0xF8},
      {L"ComboBoxItemBackgroundPointerOver",         0x33, 0x5F, 0xD0, 0xE6},
      {L"ComboBoxItemBackgroundSelected",            255,  0x2A, 0x6F, 0xC8},
      {L"ComboBoxItemBackgroundSelectedPointerOver", 255,  0x1B, 0x57, 0xA6}};

   void applyBrushes(const ResourceDictionary& dict, const BrushSpec* specs, std::size_t count)
   {
      for (std::size_t i = 0; i < count; ++i)
         dict.Insert(box_value(hstring {specs[i].key}),
                     SolidColorBrush {rgba(specs[i].a, specs[i].r, specs[i].g, specs[i].b)});
   }

   // Scope the navy overrides to this dialog: its own Resources are in scope for
   // the whole template + content subtree, so frame, toggles and combo all match
   // without disturbing any other dialog or the rest of the app.
   void applyPanelBrushes(const ContentDialog& dialog)
   {
      const ResourceDictionary res {dialog.Resources()};
      applyBrushes(res, k_frameBrushes, std::size(k_frameBrushes));
      applyBrushes(res, k_toggleBrushes, std::size(k_toggleBrushes));
      applyBrushes(res, k_comboBrushes, std::size(k_comboBrushes));
   }
}

// -----------------------------------------------------------------------------
// OSettingsDialog::Impl Definition
// -----------------------------------------------------------------------------
struct OSettingsDialog::Impl
{
   ISettingsPresenter& m_presenter;

   // One dialog at a time: ShowAsync throws if a second overlay opens, so
   // re-entrant show() calls are ignored while this is true.
   bool m_active {false};

   explicit Impl(ISettingsPresenter& presenter) :
      m_presenter {presenter}
   {}

   // Every editable control in one place, so snapshots can be loaded into the
   // view and read back without the builders knowing about state at all.
   struct Controls
   {
      ComboBox     language     {nullptr};
      ToggleSwitch alwaysOnTop  {nullptr};
      ToggleSwitch fileTypes    {nullptr};
      ToggleSwitch convertVerb  {nullptr};
      ToggleSwitch showFps      {nullptr};
      ToggleSwitch showModelInfo {nullptr};
      ToggleSwitch vsync        {nullptr};
   };

   static Controls makeControls(void)
   {
      Controls controls;
      controls.language      = makeLanguageBox();
      controls.alwaysOnTop   = makeToggle();
      controls.fileTypes     = makeToggle();
      controls.convertVerb   = makeToggle();
      controls.showFps       = makeToggle();
      controls.showModelInfo = makeToggle();
      controls.vsync         = makeToggle();
      return controls;
   }

   static void applyState(const Controls& controls, const SettingsState& state)
   {
      controls.language.SelectedIndex(indexOf(state.language));
      controls.alwaysOnTop.IsOn(state.alwaysOnTop);
      controls.fileTypes.IsOn(state.fileTypesRegistered);
      controls.convertVerb.IsOn(state.convertVerbRegistered);
      controls.showFps.IsOn(state.showFps);
      controls.showModelInfo.IsOn(state.showModelInfo);
      controls.vsync.IsOn(state.vsync);
   }

   static SettingsState stateFrom(const Controls& controls)
   {
      return {.language             = languageAt(controls.language.SelectedIndex()),
              .alwaysOnTop          = controls.alwaysOnTop.IsOn(),
              .fileTypesRegistered  = controls.fileTypes.IsOn(),
              .convertVerbRegistered = controls.convertVerb.IsOn(),
              .showFps              = controls.showFps.IsOn(),
              .showModelInfo        = controls.showModelInfo.IsOn(),
              .vsync                = controls.vsync.IsOn()};
   }

   static StackPanel makeGeneralSection(const Controls& controls, const OLocalizationService& loc)
   {
      StackPanel section {makeSection(loc.text(L"SettingsSectionGeneral"))};
      section.Children().Append(makeRow(loc.text(L"SettingsLanguageLabel"), controls.language));
      section.Children().Append(makeRow(loc.text(L"SettingsAlwaysOnTop"), controls.alwaysOnTop));
      return section;
   }

   static StackPanel makeIntegrationSection(const Controls& controls, const OLocalizationService& loc)
   {
      StackPanel section {makeSection(loc.text(L"SettingsSectionIntegration"))};
      section.Children().Append(makeRow(loc.text(L"SettingsRegisterTypes"), controls.fileTypes));
      section.Children().Append(makeRow(loc.text(L"SettingsConvertVerb"), controls.convertVerb));
      section.Children().Append(makeHint(loc.text(L"SettingsIntegrationHint")));
      return section;
   }

   static StackPanel makeViewportSection(const Controls& controls, const OLocalizationService& loc)
   {
      StackPanel section {makeSection(loc.text(L"SettingsSectionViewport"))};
      section.Children().Append(makeRow(loc.text(L"SettingsShowFps"), controls.showFps));
      section.Children().Append(makeRow(loc.text(L"SettingsShowModelInfo"), controls.showModelInfo));
      section.Children().Append(makeRow(loc.text(L"SettingsVsync"), controls.vsync));
      return section;
   }

   static StackPanel makeContent(const Controls& controls)
   {
      const OLocalizationService& loc {OLocalizationService::getInstance()};

      StackPanel content;
      content.Spacing(18);
      content.MinWidth(400);
      content.Children().Append(makeGeneralSection(controls, loc));
      content.Children().Append(makeIntegrationSection(controls, loc));
      content.Children().Append(makeViewportSection(controls, loc));
      return content;
   }

   static void configureButtons(const ContentDialog& dialog)
   {
      const OLocalizationService& loc {OLocalizationService::getInstance()};

      dialog.PrimaryButtonText(hstring {loc.text(L"SettingsSave")});
      dialog.SecondaryButtonText(hstring {loc.text(L"SettingsDefaults")});
      dialog.CloseButtonText(hstring {loc.text(L"SettingsCancel")});
      dialog.DefaultButton(ContentDialogButton::Primary);
   }

   static ContentDialog makeDialog(const XamlRoot& host, const Controls& controls)
   {
      const OLocalizationService& loc {OLocalizationService::getInstance()};

      ContentDialog dialog;
      dialog.XamlRoot(host);
      dialog.RequestedTheme(ElementTheme::Dark);
      dialog.Title(makeTitle(loc.text(L"SettingsTitle")));
      dialog.Content(makeContent(controls));
      configureButtons(dialog);
      applyStyle(dialog);
      applyPanelBrushes(dialog);
      return dialog;
   }

   // "Defaults" must not close the dialog: cancel the dismissal and reload the
   // controls with the factory snapshot instead.
   void wireDefaultsButton(const ContentDialog& dialog, const Controls& controls)
   {
      dialog.SecondaryButtonClick(
         [this, controls](ContentDialog const&, ContentDialogButtonClickEventArgs const& args) {
            args.Cancel(true);
            applyState(controls, m_presenter.defaultState());
         });
   }

   ContentDialog buildView(const XamlRoot& host, const Controls& controls)
   {
      ContentDialog dialog {makeDialog(host, controls)};
      wireDefaultsButton(dialog, controls);
      return dialog;
   }

   // Guard the overlay: if WinUI rejects a second ContentDialog on this XamlRoot
   // it throws, so swallow it and report "no result" instead of crashing the
   // fire_and_forget coroutine (an unhandled throw there terminates the app).
   static Windows::Foundation::IAsyncOperation<ContentDialogResult> showDialog(ContentDialog dialog)
   {
      try
      {
         co_return co_await dialog.ShowAsync();
      }
      catch (const winrt::hresult_error&)
      {
         co_return ContentDialogResult::None;
      }
   }

   // By-value parameters keep host and callbacks alive across the suspension;
   // the Impl itself is kept alive by the window that owns the dialog object.
   fire_and_forget run(XamlRoot host, Callbacks callbacks)
   {
      // RAII reset so a thrown ShowAsync (another ContentDialog already open on
      // this XamlRoot) never leaves Options stuck disabled with m_active true.
      m_active = true;
      auto clearGuard {wil::scope_exit([this] { m_active = false; })};

      Controls controls {makeControls()};
      applyState(controls, m_presenter.currentState());

      ContentDialog dialog {buildView(host, controls)};
      const ContentDialogResult result {co_await showDialog(dialog)};

      if (result != ContentDialogResult::Primary || !callbacks.onApplied)
         co_return;

      // Let this dialog fully close before the host callback runs: WinUI allows
      // only one ContentDialog per XamlRoot, so an apply that opens another (the
      // restart prompt on a language change) would otherwise throw into the void.
      co_await wil::resume_foreground(dialog.DispatcherQueue());
      callbacks.onApplied(m_presenter.apply(stateFrom(controls)));
   }
};

// -----------------------------------------------------------------------------
// OSettingsDialog Implementation
// -----------------------------------------------------------------------------
OSettingsDialog::OSettingsDialog(ISettingsPresenter& presenter) :
   m_pImpl {std::make_unique<Impl>(presenter)}
{}
// -----------------------------------------------------------------------------
OSettingsDialog::~OSettingsDialog() noexcept = default;
// -----------------------------------------------------------------------------
void OSettingsDialog::show(const winrt::Microsoft::UI::Xaml::XamlRoot& host, const Callbacks& callbacks)
{
   if (m_pImpl->m_active)
      return;

   m_pImpl->run(host, callbacks);
}
// -----------------------------------------------------------------------------
