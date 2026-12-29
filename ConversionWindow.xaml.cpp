#include "pch.h"
#include "ConversionWindow.xaml.h"
#include "OAyzitSettings.hpp"
#include "LocalizedDialog.hpp"
#include "AyzitPaths.hpp"
#include "framework/GUI/Dialog/ODialogService.hpp"
#include "framework/Core/Localization/OLocalizationService.hpp"
#include "framework/Graphics/ModelConversion/OModelConverter.hpp"
#include "framework/Graphics/ModelConversion/ModelConversionRequest.hpp"

#include <shtypes.h>
#include <shobjidl_core.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cwctype>
#include <filesystem>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <vector>
#if __has_include("ConversionWindow.g.cpp")
#include "ConversionWindow.g.cpp"
#endif

namespace winrt
{
   using namespace Microsoft::UI::Xaml;
   using namespace Microsoft::UI::Xaml::Controls;
   using namespace Microsoft::UI::Windowing;
}

using winrt::Windows::Foundation::IInspectable;
using winrt::hstring;

using anka::Core::Localization::OLocalizationService;
using anka::GUI::Dialog::DialogSeverity;
using anka::GUI::Dialog::ODialogService;
using anka::Graphics::ModelConversion::ModelConversionRequest;
using anka::Graphics::ModelConversion::OModelConverter;
using anka::Graphics::ModelConversion::OTextureEmbeddingChoice;
using anka::Graphics::ModelConversion::TextureEmbedding;
using anka::Graphics::ModelConversion::WritableModelFormat;
using ayzit::Settings::OAyzitSettings;

// Win32 plumbing kept file-local, so the shell headers never leak past this unit.
namespace
{
   // The native "pick a folder" dialog, configured for filesystem folders only.
   winrt::com_ptr<IFileOpenDialog> makeFolderDialog()
   {
      winrt::com_ptr<IFileOpenDialog> dialog;
      winrt::check_hresult(CoCreateInstance(CLSID_FileOpenDialog, nullptr,
                                            CLSCTX_INPROC_SERVER, IID_PPV_ARGS(dialog.put())));

      FILEOPENDIALOGOPTIONS options {};
      dialog->GetOptions(&options);
      dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
      return dialog;
   }

   std::wstring shellItemPath(IShellItem* item)
   {
      PWSTR raw {nullptr};
      winrt::check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH, &raw));

      std::wstring path {raw};
      CoTaskMemFree(raw);
      return path;
   }

   // Show the folder picker modally over 'owner'; empty string if the user cancels.
   std::wstring pickFolder(HWND owner)
   {
      winrt::com_ptr<IFileOpenDialog> dialog {makeFolderDialog()};
      if (dialog->Show(owner) != S_OK) {
         return {};
      }

      winrt::com_ptr<IShellItem> item;
      winrt::check_hresult(dialog->GetResult(item.put()));
      return shellItemPath(item.get());
   }

   // ── File-name sanitizing ─────────────────────────────────────────────────────
   // The single-conversion name comes verbatim from a free TextBox, so it may carry
   // separators ('sub/hero' would escape the chosen folder), Windows-illegal chars
   // (':','?',… make Assimp's Export fail with a generic error), or a reserved
   // device name (CON/NUL). We scrub it down to a plain stem before it reaches the
   // path composer, so the output is always a real file in the chosen directory.

   // A reserved DOS device name resolves to a device, not a file, on every Windows
   // version — even with an extension — so 'CON.fbx' would never write. Compare
   // case-insensitively against the canonical list.
   bool isReservedDeviceName(std::wstring const& name)
   {
      static constexpr std::array<std::wstring_view, 22> reserved {
         L"con", L"prn", L"aux", L"nul",
         L"com1", L"com2", L"com3", L"com4", L"com5", L"com6", L"com7", L"com8", L"com9",
         L"lpt1", L"lpt2", L"lpt3", L"lpt4", L"lpt5", L"lpt6", L"lpt7", L"lpt8", L"lpt9"};

      std::wstring lower {name};
      std::transform(lower.begin(), lower.end(), lower.begin(),
                     [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
      return std::find(reserved.begin(), reserved.end(), lower) != reserved.end();
   }

   // Drop every char the file system forbids: the Windows-invalid set, path
   // separators (so the name can't walk out of the directory) and control chars.
   std::wstring stripInvalidChars(std::wstring const& name)
   {
      static constexpr std::wstring_view invalid {L"<>:\"/\\|?*"};
      std::wstring clean;
      clean.reserve(name.size());

      for (wchar_t c : name) {
         if (c >= 0x20 && invalid.find(c) == std::wstring_view::npos) {
            clean.push_back(c);
         }
      }
      return clean;
   }

   // Turn arbitrary user text into a safe, dot-less file stem, or "model" when the
   // input scrubs away to nothing (or names a device) — never an empty/invalid path.
   std::wstring sanitizeFileName(std::wstring const& name)
   {
      std::wstring clean {stripInvalidChars(name)};

      // A trailing dot or space is silently stripped by the OS on create, which
      // would desync the written file from the intended name — trim them ourselves.
      const std::size_t end {clean.find_last_not_of(L". ")};
      clean = (end == std::wstring::npos) ? std::wstring {} : clean.substr(0, end + 1);

      return (clean.empty() || isReservedDeviceName(clean)) ? std::wstring {L"model"} : clean;
   }

   // Give a batch output name that has already been emitted this run a "_2"/"_3"/…
   // suffix, so two sources sharing a stem (C:/a/model.obj + C:/b/model.obj, both
   // targeting one folder) write distinct files instead of the second silently
   // overwriting the first. Keys are lowered because the output folder is on a
   // case-insensitive Windows file system. Mirrors the source-overwrite policy in
   // OModelConverter::safeOutputPath, one layer up where the whole batch is known.
   std::wstring uniqueOutputName(std::wstring const& stem, std::unordered_set<std::wstring>& used)
   {
      auto key = [](std::wstring const& s) {
         std::wstring lower {s};
         std::transform(lower.begin(), lower.end(), lower.begin(),
                        [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
         return lower;
      };

      std::wstring candidate {stem};
      for (std::size_t n {2}; !used.insert(key(candidate)).second; ++n) {
         candidate = stem + L"_" + std::to_wstring(n);
      }
      return candidate;
   }

   // The collision-free output stem for one source. A single conversion uses the
   // user's chosen name; a batch keeps each file's own stem, suffixed (_2, _3…)
   // when two sources share it so their subfolders and outputs stay distinct.
   std::wstring resolveOutputName(bool batch, std::wstring const& source,
                                  std::wstring const& singleName, std::unordered_set<std::wstring>& used)
   {
      if (!batch) {
         return singleName;
      }

      const std::wstring stem {std::filesystem::path {source}.stem().wstring()};
      return uniqueOutputName(stem, used);
   }

   // Where one converted model is written. A batch gives each model its own
   // subfolder of the chosen directory (chosenDir/<name>/), so its textures — the
   // sidecar files Ayzıt writes AND the textures/ folder Assimp's FBX exporter
   // emits — live in a private namespace and cannot overwrite a sibling's. A single
   // conversion writes straight into the chosen directory, unchanged.
   std::wstring outputDirectoryFor(bool batch, std::wstring const& root, std::wstring const& name)
   {
      return batch ? (std::filesystem::path {root} / name).wstring() : root;
   }
}

namespace winrt::Ayzit::implementation
{
   ConversionWindow::ConversionWindow()
   {
      InitializeComponent();
      ConfigureTitleBar();
      ConfigurePresenter();
      Closed({this, &ConversionWindow::OnWindowClosed});
   }

   // Mirror MainWindow's chrome: strip the native caption (keep the resize border)
   // and register our own drag region.
   void ConversionWindow::ConfigureTitleBar()
   {
      GetPresenter().SetBorderAndTitleBar(true, false);
      ExtendsContentIntoTitleBar(true);
      SetTitleBar(TitleBarDragArea());
   }

   // A fixed-size dialog: no resize, maximize or minimize — it behaves like a modal.
   void ConversionWindow::ConfigurePresenter()
   {
      auto presenter = GetPresenter();
      presenter.IsResizable(false);
      presenter.IsMaximizable(false);
      presenter.IsMinimizable(false);
   }

   // One-shot setup after construction: bind sources + owner, own the owner so we
   // stack above it, restore saved choices, prefill the name and go modal.
   void ConversionWindow::configure(std::vector<std::wstring> const& sourcePaths, HWND owner)
   {
      m_sourcePaths = sourcePaths;
      m_owner       = owner;

      if (m_owner) {
         ::SetWindowLongPtrW(getHWND(), GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(m_owner));
      }

      BuildFormatList();
      LoadPreferences();
      PrefillFromSource();
      RefreshSourceSummary();
      CenterOnOwner();
      DisableOwner(true);
   }

   void ConversionWindow::appendSources(std::vector<std::wstring> const& sourcePaths)
   {
      for (std::wstring const& path : sourcePaths) {
         if (std::find(m_sourcePaths.begin(), m_sourcePaths.end(), path) == m_sourcePaths.end()) {
            m_sourcePaths.push_back(path);
         }
      }

      RefreshSourceSummary();
      Activate();
   }

   // Fill the format dropdown with every format the converter can export to, asking
   // it at runtime so the list never offers a target the Assimp build cannot write
   // (Tag = the Assimp format id, Content = its display label). Formats whose
   // writer drops animations are remembered so selecting one raises the warning, and
   // every format's texture rule so selecting it sets up the embed switch.
   void ConversionWindow::BuildFormatList()
   {
      auto items = FormatBox().Items();
      items.Clear();

      for (const WritableModelFormat& format : OModelConverter::getInstance().writableFormats()) {
         ComboBoxItem item;
         item.Content(box_value(hstring {format.label}));
         item.Tag(box_value(hstring {format.formatId}));
         items.Append(item);
         RememberFormatRules(format);
      }
   }

   // What the window must know about a format once it is picked: how it treats textures, and
   // whether its writer drops animations.
   void ConversionWindow::RememberFormatRules(WritableModelFormat const& format)
   {
      m_textureRules.insert_or_assign(format.formatId, format.textureEmbedding);
      if (!format.carriesAnimations)
         m_staticFormatIds.insert(format.formatId);
   }

   // Read the saved format, output directory and embed flag from the ini and
   // reflect them in the controls; an empty directory falls back to the source's
   // own folder.
   void ConversionWindow::LoadPreferences()
   {
      m_settings = std::make_unique<OAyzitSettings>(L"OAyzitSettings", ayzit::Paths::userDataDirectory());
      m_settings->load();

      m_embedChoice = OTextureEmbeddingChoice {m_settings->isConvertEmbedTexturesEnabled()};
      selectFormat(m_settings->getConvertFormat());
      SyncEmbedSwitch();   // selecting may have fired OnFormatChanged already, or fire it later

      const std::wstring savedDir {m_settings->getConvertOutputDirectory()};
      OutputDirBox().Text(hstring {savedDir.empty() ? sourceDirectory() : savedDir});
   }

   // Select the combo entry whose Tag matches the saved format id; default to the
   // first format when nothing (or nothing recognized) was saved.
   void ConversionWindow::selectFormat(std::wstring const& formatId)
   {
      auto items = FormatBox().Items();
      for (uint32_t i = 0; i < items.Size(); ++i) {
         auto tag = items.GetAt(i).as<ComboBoxItem>().Tag();
         if (tag && std::wstring {unbox_value<hstring>(tag)} == formatId) {
            FormatBox().SelectedIndex(static_cast<int32_t>(i));
            return;
         }
      }
      FormatBox().SelectedIndex(0);
   }

   void ConversionWindow::PrefillFromSource()
   {
      if (!isBatch() && !m_sourcePaths.empty()) {
         NameBox().Text(hstring {std::filesystem::path {m_sourcePaths.front()}.stem().wstring()});
      }
   }

   // ── Source presentation ────────────────────────────────────────────────────

   bool ConversionWindow::isBatch() const
   {
      return m_sourcePaths.size() > 1;
   }

   void ConversionWindow::RefreshSourceSummary()
   {
      SourceBox().Text(hstring {sourceSummary()});
      ToolTipService::SetToolTip(SourceBox(), box_value(hstring {joinedSources()}));
      SyncNameBoxMode();
   }

   // A batch cannot honour one custom name, so the box is parked with an
   // explanatory placeholder instead of silently ignoring the user's input.
   void ConversionWindow::SyncNameBoxMode()
   {
      NameBox().IsEnabled(!isBatch());

      if (isBatch()) {
         NameBox().Text(hstring {OLocalizationService::getInstance().text(L"ConvNameBatch")});
      }
   }

   // Raise the amber note under the format box while the chosen target cannot
   // keep animations, so the loss is visible before Convert is ever clicked.
   void ConversionWindow::SyncAnimationWarning()
   {
      const bool drops {m_staticFormatIds.contains(SelectedFormatId())};
      AnimWarningPanel().Visibility(drops ? Visibility::Visible : Visibility::Collapsed);
   }

   // The switch is read only when its value matters. A forced value is not the user's, and
   // the choice ignores it by itself.
   void ConversionWindow::ReadEmbedSwitch()
   {
      m_embedChoice.choose(EmbedTexturesToggle().IsOn());
   }

   // What this run does with the textures, and what the user would like in general: the two
   // differ under a format that forces the answer, and only the wish is saved.
   void ConversionWindow::ReadEmbedding(ConvertPlan& plan)
   {
      ReadEmbedSwitch();
      plan.embed          = m_embedChoice.isEmbedding();
      plan.preferredEmbed = m_embedChoice.preferred();
   }

   // Gray the switch out while the target leaves no choice, showing what will happen: on for
   // GLB, off for OBJ and the like. The user's own setting returns with a format that asks.
   void ConversionWindow::SyncEmbedSwitch()
   {
      const auto rule = m_textureRules.find(SelectedFormatId());
      m_embedChoice.setFormat(rule != m_textureRules.end() ? rule->second : TextureEmbedding::Never);

      EmbedTexturesToggle().IsEnabled(m_embedChoice.isEditable());
      EmbedTexturesToggle().IsOn(m_embedChoice.isEmbedding());
   }

   std::wstring ConversionWindow::sourceSummary() const
   {
      if (!isBatch()) {
         return m_sourcePaths.empty() ? std::wstring {} : m_sourcePaths.front();
      }

      const std::size_t count {m_sourcePaths.size()};
      return std::vformat(OLocalizationService::getInstance().text(L"ConvSourceCount"),
                          std::make_wformat_args(count));
   }

   std::wstring ConversionWindow::joinedSources() const
   {
      std::wstring joined;
      for (std::wstring const& path : m_sourcePaths) {
         joined += (joined.empty() ? L"" : L"\n") + path;
      }

      return joined;
   }

   // Center the window over the owner, or over the primary monitor's work area when
   // opened stand-alone. The fixed size is authored in logical pixels and scaled to
   // the window's DPI here — MoveAndResize takes physical pixels, and on a scaled
   // display an unscaled 540 would clip the action row off the resize-less window.
   void ConversionWindow::CenterOnOwner()
   {
      RECT area {};
      if (!(m_owner && ::GetWindowRect(m_owner, &area))) {
         ::SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
      }

      const int width  = scaledByDpi(k_windowWidth);
      const int height = scaledByDpi(k_windowHeight);
      const int x = area.left + ((area.right - area.left) - width) / 2;
      const int y = area.top + ((area.bottom - area.top) - height) / 2;
      AppWindow().MoveAndResize({x, y, width, height});
   }

   // Logical (96-DPI) units to physical pixels at this window's current DPI.
   int ConversionWindow::scaledByDpi(int logical) const
   {
      return ::MulDiv(logical, static_cast<int>(::GetDpiForWindow(getHWND())), USER_DEFAULT_SCREEN_DPI);
   }

   // Block all input to the owner while the dialog is up (Win32 EnableWindow), and
   // hand focus back to it on close — the classic owned-modal behavior.
   void ConversionWindow::DisableOwner(bool disable)
   {
      if (!m_owner) {
         return;
      }

      ::EnableWindow(m_owner, disable ? FALSE : TRUE);
      if (!disable) {
         ::SetForegroundWindow(m_owner);
      }
   }

   void ConversionWindow::OnWindowClosed(IInspectable const&, WindowEventArgs const&)
   {
      m_closed = true;
      DisableOwner(false);
   }

   // ── Title bar ──────────────────────────────────────────────────────────────

   void ConversionWindow::OnCloseClick(IInspectable const&, RoutedEventArgs const&)
   {
      Close();
   }

   // ── Actions ──────────────────────────────────────────────────────────────────

   void ConversionWindow::OnBrowseClick(IInspectable const&, RoutedEventArgs const&)
   {
      const std::wstring folder {pickFolder(getHWND())};
      if (!folder.empty()) {
         OutputDirBox().Text(hstring {folder});
      }
   }

   void ConversionWindow::OnCancelClick(IInspectable const&, RoutedEventArgs const&)
   {
      Close();
   }

   // Fires for the user's picks AND the programmatic restore in LoadPreferences,
   // so the warning is already correct when the window first appears. The embed switch
   // is read first: it still shows the user's choice under the previous format.
   void ConversionWindow::OnFormatChanged(IInspectable const&, SelectionChangedEventArgs const&)
   {
      ReadEmbedSwitch();
      SyncEmbedSwitch();
      SyncAnimationWarning();
   }

   // Read the form into a plan, persist the choices, run the conversion over every
   // source OFF the UI thread (a large re-import + export can take seconds), then
   // resume onto it to report. fire_and_forget: a strong ref keeps the window alive
   // across the awaits and the body is guarded so no exception escapes to terminate.
   winrt::fire_and_forget ConversionWindow::OnConvertClick(IInspectable const&, RoutedEventArgs const&)
   {
      auto lifetime {get_strong()};

      try {
         ConvertPlan plan;
         if (!ReadAndValidate(plan)) {
            co_return;
         }

         PersistChoices(plan);
         SetBusy(true);

         co_await winrt::resume_background();
         const std::size_t converted {RunPlan(plan)};

         co_await wil::resume_foreground(DispatcherQueue());
         if (!m_closed)
            FinishConversion(converted, plan.total);
      } catch (...) {
         ReportConversionError();
      }
   }

   // ── Convert pipeline helpers ───────────────────────────────────────────────

   // Capture every control value on the UI thread (so the off-thread step touches
   // no XAML), then validate; an incomplete form warns and stops the run.
   bool ConversionWindow::ReadAndValidate(ConvertPlan& plan)
   {
      ReadEmbedding(plan);
      plan.formatId   = SelectedFormatId();
      plan.directory  = ResolvedOutputDirectory();
      plan.sources    = m_sourcePaths;
      // Scrub the free-typed name to a safe stem so a separator can't escape the
      // output folder and an illegal char/device name can't fail the export silently.
      plan.singleName = isBatch() ? std::wstring {} : sanitizeFileName(std::wstring {NameBox().Text()});
      plan.total      = plan.sources.size();

      if (IsFormValid(plan.directory)) {
         return true;
      }

      ayzit::GUI::showLocalizedMessage(dialogs(), L"ConvertInvalidTitle", L"ConvertInvalidMessage", DialogSeverity::Warning);
      return false;
   }

   std::wstring ConversionWindow::SelectedFormatId()
   {
      auto selected = FormatBox().SelectedItem();
      if (!selected) {
         return L"fbx";
      }

      auto tag = selected.as<ComboBoxItem>().Tag();
      return tag ? std::wstring {unbox_value<hstring>(tag)} : std::wstring {L"fbx"};
   }

   std::wstring ConversionWindow::ResolvedOutputDirectory()
   {
      const std::wstring text {OutputDirBox().Text()};
      return text.empty() ? sourceDirectory() : text;
   }

   std::wstring ConversionWindow::sourceDirectory() const
   {
      if (m_sourcePaths.empty()) {
         return {};
      }

      return std::filesystem::path {m_sourcePaths.front()}.parent_path().wstring();
   }

   // A batch needs no name (each file keeps its own stem); a single conversion
   // needs the chosen one.
   bool ConversionWindow::IsFormValid(std::wstring const& directory)
   {
      if (directory.empty() || m_sourcePaths.empty()) {
         return false;
      }

      return isBatch() || !std::wstring {NameBox().Text()}.empty();
   }

   // The off-thread step: convert every source and count the successes. A batch
   // gives each model its OWN subfolder of the chosen directory, so two sources
   // that reference a same-named texture can no longer overwrite each other in one
   // shared folder. Static and XAML-free; per-source throws are swallowed in
   // RunOne, so this never throws out of the background thread into fire_and_forget.
   std::size_t ConversionWindow::RunPlan(ConvertPlan const& plan)
   {
      const bool batch {plan.sources.size() > 1};
      std::size_t converted {0};
      std::unordered_set<std::wstring> usedNames;

      for (std::wstring const& source : plan.sources) {
         converted += RunOne(source, plan, batch, usedNames) ? 1 : 0;
      }

      return converted;
   }

   // Convert one source: resolve a collision-free output name and (for a batch) its
   // own subfolder, create that directory up front so Assimp's export can't fail on
   // a missing path, then run the conversion. Any per-source throw (a pathological
   // path, out-of-memory) is swallowed as a failed file so the batch carries on.
   bool ConversionWindow::RunOne(std::wstring const& source, ConvertPlan const& plan, bool batch,
                                 std::unordered_set<std::wstring>& usedNames)
   {
      try {
         const std::wstring name {resolveOutputName(batch, source, plan.singleName, usedNames)};
         const std::wstring directory {outputDirectoryFor(batch, plan.directory, name)};

         std::error_code ec;
         std::filesystem::create_directories(directory, ec);

         const ModelConversionRequest request {source, directory, name, plan.formatId, plan.embed};
         return OModelConverter::getInstance().convert(request).success;
      } catch (...) {
         return false;
      }
   }

   void ConversionWindow::PersistChoices(ConvertPlan const& plan)
   {
      settings().setConvertFormat(plan.formatId);
      settings().setConvertOutputDirectory(plan.directory);
      settings().setConvertEmbedTexturesEnabled(plan.preferredEmbed);
      settings().save();
   }

   // Show "Converting…" and lock every dismissal while a run is in flight: a second
   // Convert can't launch a concurrent export to the same path, and Close/Cancel
   // can't tear the window down before the worker resumes onto the UI thread to
   // report (which would touch a dead XamlRoot).
   void ConversionWindow::SetBusy(bool busy)
   {
      BusyText().Visibility(busy ? Visibility::Visible : Visibility::Collapsed);
      ConvertBtn().IsEnabled(!busy);
      CancelBtn().IsEnabled(!busy);
      CloseBtn().IsEnabled(!busy);
   }

   void ConversionWindow::FinishConversion(std::size_t converted, std::size_t total)
   {
      SetBusy(false);
      ReportOutcome(converted, total);
   }

   void ConversionWindow::ReportConversionError()
   {
      if (m_closed)
         return;

      SetBusy(false);
      ayzit::GUI::showLocalizedMessage(dialogs(), L"ConvertFailedTitle", L"ConvertFailedMessage", DialogSeverity::Error);
   }

   // Tell the user what happened: nothing converted is an error, a partial batch is
   // a warning that keeps the dialog open for another try, and a full success
   // acknowledges then closes the dialog.
   void ConversionWindow::ReportOutcome(std::size_t converted, std::size_t total)
   {
      const OLocalizationService& loc {OLocalizationService::getInstance()};
      if (converted == 0) {
         dialogs().showMessage({loc.text(L"ConvertFailedTitle"), loc.text(L"ConvertFailedMessage"), DialogSeverity::Error});
         return;
      }

      if (converted < total) {
         dialogs().showMessage({loc.text(L"ConvertDoneTitle"), partialMessage(converted, total), DialogSeverity::Warning});
         return;
      }

      dialogs().showMessage({loc.text(L"ConvertDoneTitle"), doneMessage(total), DialogSeverity::Information},
                            [lifetime = get_strong()] { lifetime->Close(); });
   }

   std::wstring ConversionWindow::doneMessage(std::size_t total) const
   {
      const OLocalizationService& loc {OLocalizationService::getInstance()};
      if (total == 1) {
         return loc.text(L"ConvertDoneMessage");
      }

      return std::vformat(loc.text(L"ConvertBatchDoneMessage"), std::make_wformat_args(total));
   }

   std::wstring ConversionWindow::partialMessage(std::size_t converted, std::size_t total) const
   {
      return std::vformat(OLocalizationService::getInstance().text(L"ConvertBatchPartialMessage"),
                          std::make_wformat_args(converted, total));
   }

   // ── Private helpers ─────────────────────────────────────────────────────────

   ayzit::Settings::IAyzitSettings& ConversionWindow::settings()
   {
      return *m_settings;
   }

   anka::GUI::Dialog::IDialogService& ConversionWindow::dialogs()
   {
      auto& service {ODialogService::getInstance()};
      service.setHost(Content().XamlRoot());
      return service;
   }

   HWND ConversionWindow::getHWND() const
   {
      HWND hwnd {nullptr};
      winrt::check_hresult(this->try_as<::IWindowNative>()->get_WindowHandle(&hwnd));
      return hwnd;
   }

   OverlappedPresenter ConversionWindow::GetPresenter()
   {
      return AppWindow().Presenter().as<OverlappedPresenter>();
   }
}
