#pragma once
#include "ConversionWindow.g.h"
#include "IAyzitSettings.hpp"
#include "framework/Graphics/ModelConversion/OTextureEmbeddingChoice.hpp"
#include "framework/System/Windows/windows.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Forward-declared so the window depends only on the dialog abstraction; the
// concrete service is pulled in by the .cpp.
namespace anka::GUI::Dialog { class IDialogService; }

namespace winrt::Ayzit::implementation
{
    // A modal-style conversion dialog hosted in its own WinUI window. It is opened
    // by MainWindow when a model is loaded (centered over it, with the main window
    // disabled until this closes), but is self-sufficient: given no owner it
    // centers on the desktop, so the app can also start straight into it from a
    // "Convert with Ayzıt" shell launch.
    //
    // The chosen format, output directory and embed-textures choice round-trip
    // through the .ini via IAyzitSettings; the actual model work is delegated to
    // OModelConverter and runs off the UI thread, so this class owns only
    // presentation, the busy state and the modal lifetime.
    struct ConversionWindow : ConversionWindowT<ConversionWindow>
    {
        ConversionWindow();

        // Bind the window to its source models and (optional) owner, fill the
        // format list with everything Assimp can export to, load the saved
        // preferences and center it. Called once after construction, before
        // Activate(). Not projected — it is only used from C++ (MainWindow / App).
        void configure(std::vector<std::wstring> const& sourcePaths, HWND owner);

        // Merge more source files into an already-open dialog (no duplicates) and
        // bring it to the front — how files from later "Convert with Ayzıt"
        // invocations join the batch over the instance channel.
        void appendSources(std::vector<std::wstring> const& sourcePaths);

        // Title bar
        void OnCloseClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);

        // Actions
        void OnBrowseClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnCancelClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        winrt::fire_and_forget OnConvertClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnFormatChanged(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const&);

        // Modal lifetime
        void OnWindowClosed(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::WindowEventArgs const&);

    private:

        // Everything the convert run needs, captured on the UI thread so the
        // off-thread step (RunPlan) touches no XAML. singleName is empty for a
        // batch (each file keeps its own stem).
        struct ConvertPlan
        {
            std::vector<std::wstring> sources;
            std::wstring              formatId;
            std::wstring              directory;
            std::wstring              singleName;
            bool                      embed {true};            // what this run does
            bool                      preferredEmbed {true};   // the user's own wish, worth saving
            std::size_t               total {0};
        };

        std::unique_ptr<ayzit::Settings::IAyzitSettings> m_settings;
        std::vector<std::wstring>                        m_sourcePaths;
        HWND                                             m_owner {nullptr};

        // Format ids whose writer drops animations (from WritableModelFormat's
        // carriesAnimations, captured while the combo is filled) — the lookup
        // behind the inline warning under the format box.
        std::unordered_set<std::wstring>                 m_staticFormatIds;

        // Each format's texture rule, and the embed switch's state under the rule of the
        // selected one: some formats must embed, some cannot, the rest let the user pick.
        std::unordered_map<std::wstring, anka::Graphics::ModelConversion::TextureEmbedding> m_textureRules;
        anka::Graphics::ModelConversion::OTextureEmbeddingChoice m_embedChoice;

        // Set once the window has closed, so the off-thread convert's UI-thread
        // continuation can bail instead of touching a torn-down XamlRoot (the user
        // can still Alt+F4 mid-conversion even with the buttons disabled).
        bool                                             m_closed {false};

        static constexpr int k_windowWidth  {460};
        static constexpr int k_windowHeight {540};

        // Construction / configuration helpers (keep each method a thin step).
        void ConfigureTitleBar();
        void ConfigurePresenter();
        void BuildFormatList();
        void RememberFormatRules(anka::Graphics::ModelConversion::WritableModelFormat const& format);
        void LoadPreferences();
        void PrefillFromSource();
        void CenterOnOwner();
        int  scaledByDpi(int logical) const;
        void DisableOwner(bool disable);
        void selectFormat(std::wstring const& formatId);
        std::wstring sourceDirectory() const;

        // Source presentation: one path reads as itself, a batch as a count with
        // the full list in the tooltip; the name box only applies to a single
        // file (a batch keeps each file's own stem).
        bool isBatch() const;
        void RefreshSourceSummary();
        void SyncNameBoxMode();
        void SyncAnimationWarning();

        // The embed switch: take over what the user set, and show what the selected
        // format makes of it (forced on, forced off, or free to choose).
        void ReadEmbedSwitch();
        void ReadEmbedding(ConvertPlan& plan);
        void SyncEmbedSwitch();
        std::wstring sourceSummary() const;
        std::wstring joinedSources() const;

        // Convert-click pipeline: read the form into a plan, persist the choices,
        // run the conversion over every source off the UI thread, report back.
        ayzit::Settings::IAyzitSettings& settings();
        std::wstring SelectedFormatId();
        std::wstring ResolvedOutputDirectory();
        bool IsFormValid(std::wstring const& directory);
        bool ReadAndValidate(ConvertPlan& plan);
        void PersistChoices(ConvertPlan const& plan);
        static std::size_t RunPlan(ConvertPlan const& plan);
        static bool RunOne(std::wstring const& source, ConvertPlan const& plan, bool batch,
                           std::unordered_set<std::wstring>& usedNames);
        void SetBusy(bool busy);
        void FinishConversion(std::size_t converted, std::size_t total);
        void ReportConversionError();
        void ReportOutcome(std::size_t converted, std::size_t total);
        std::wstring doneMessage(std::size_t total) const;
        std::wstring partialMessage(std::size_t converted, std::size_t total) const;

        // Themed dialog service, anchored on this window's live XamlRoot.
        anka::GUI::Dialog::IDialogService& dialogs();

        HWND getHWND() const;
        Microsoft::UI::Windowing::OverlappedPresenter GetPresenter();
    };
}

namespace winrt::Ayzit::factory_implementation
{
    struct ConversionWindow : ConversionWindowT<ConversionWindow, implementation::ConversionWindow>
    {
    };
}
