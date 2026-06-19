#include "pch.h"
#include "App.xaml.h"
#include "MainWindow.xaml.h"
#include "ConversionWindow.xaml.h"
#include "LaunchRequest.hpp"
#include "Language.hpp"
#include "OAyzitSettings.hpp"
#include "OShellIntegration.hpp"
#include "AyzitPaths.hpp"
#include "framework/Core/Localization/OLocalizationService.hpp"
#include "framework/GUI/Dialog/ODialogService.hpp"
#include "framework/System/Instance/OInstanceChannel.hpp"
#include "framework/System/Shell/OShellRegistrar.hpp"

#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using namespace winrt;
using namespace Microsoft::UI::Xaml;

using anka::Core::Localization::OLocalizationService;
using ayzit::Launch::LaunchMode;
using ayzit::Launch::LaunchRequest;

// To learn more about WinUI, the WinUI project structure,
// and more about our project templates, see: http://aka.ms/winui-project-info.

namespace
{
   // The saved UI-language choice as a BCP-47 tag, or empty when none is set (so
   // the app opens in the OS display language). The app owns the language set, so
   // it converts its stored choice to the tag the resource service expects.
   std::optional<std::wstring> savedLanguageTag()
   {
      ayzit::Settings::OAyzitSettings settings {
         L"OAyzitSettings", ayzit::Paths::userDataDirectory()};
      settings.load();

      const std::optional<ayzit::Localization::Language> language {settings.getLanguage()};
      if (!language)
         return std::nullopt;

      return std::wstring {ayzit::Localization::toBcp47(*language)};
   }

   // Hand the framework dialog service Ayzit's chrome — the app ContentDialog
   // style and the button captions in the resolved language — so its dialogs
   // match the rest of the UI without the framework knowing any Ayzit specifics.
   void configureDialogs()
   {
      const OLocalizationService& loc {OLocalizationService::getInstance()};
      anka::GUI::Dialog::ODialogService::getInstance().configure({
         .styleKey    = L"AyzitPanelDialogStyle",   // navy "Gece Mavisi" — matches the control panel + Options/About
         .okCaption   = loc.text(L"CommonOk"),
         .yesCaption  = loc.text(L"CommonYes"),
         .noCaption   = loc.text(L"CommonNo"),
         .accentColor = 0xFF5FD0E6,                 // ice-cyan title + info icon
         .bodyColor   = 0xFFE6EEF8});               // cool-white message text
   }

   // A fresh coordinator bound to the process-wide registrar. Cheap to build (it
   // only wraps the reference), so each shell branch makes its own.
   std::unique_ptr<ayzit::Shell::IShellIntegration> shellIntegration()
   {
      return std::make_unique<ayzit::Shell::OShellIntegration>(
         anka::System::Shell::OShellRegistrar::getInstance());
   }

   std::wstring channelName()
   {
      return std::wstring {ayzit::Launch::k_instanceChannel};
   }

   // A restart spawns its successor while still alive, so the successor cannot
   // claim the channel until this process exits and frees the mutex. Poll for it —
   // bounded so a predecessor that refuses to die can never hang the restart.
   constexpr int   k_relaunchClaimAttempts {60};
   constexpr DWORD k_relaunchClaimDelayMs  {50};   // ~3 s ceiling

   // A conversion-only owner can absorb more convert files; any other forwarded
   // launch just pulls the dialog forward (there is no viewer in this process).
   void deliverToConversion(winrt::Ayzit::implementation::ConversionWindow& conversion,
                            const LaunchRequest& request)
   {
      if (request.mode == LaunchMode::Convert && !request.files.empty()) {
         conversion.appendSources(request.files);
         return;
      }

      conversion.Activate();
   }

   // Append a fatal startup error to %TEMP%\ayzit_startup_error.log so a crash
   // before any window exists leaves a trace. Best-effort: never throws itself.
   void logStartupFailure(winrt::hresult code, winrt::hstring const& message) noexcept
   {
      try {
         const auto path = std::filesystem::temp_directory_path() / L"ayzit_startup_error.log";
         std::wofstream {path, std::ios::app} << std::format(
            L"HRESULT 0x{:08X}  {}\n", static_cast<uint32_t>(code), std::wstring_view {message});
      } catch (...) {
      }
   }
}

namespace winrt::Ayzit::implementation
{
    /// <summary>
    /// Initializes the singleton application object.  This is the first line of authored code
    /// executed, and as such is the logical equivalent of main() or WinMain().
    /// </summary>
    App::App()
    {
        // Xaml objects should not call InitializeComponent during construction.
        // See https://github.com/microsoft/cppwinrt/tree/master/nuget#initializecomponent

        UnhandledException([](IInspectable const&, UnhandledExceptionEventArgs const& e)
        {
            logStartupFailure(e.Exception(), e.Message());
            if (IsDebuggerPresent())
                __debugbreak();
        });
    }

    // Out-of-line so the unique_ptr member deletes a complete IInstanceChannel.
    App::~App() = default;

    /// <summary>
    /// Invoked when the application is launched.
    /// </summary>
    /// <param name="e">Details about the launch request and process.</param>
    void App::OnLaunched([[maybe_unused]] LaunchActivatedEventArgs const& e)
    {
        // Resolve the display language before any UI loads, so the x:Uid layer and
        // code-behind lookups resolve against the same language: a saved choice is
        // forced onto the resource system; otherwise the OS display language wins.
        OLocalizationService::getInstance().initialize(savedLanguageTag());

        const LaunchRequest request {ayzit::Launch::parseCommandLine()};
        if (HandleShellMaintenance(request)) {
            Exit();
            return;
        }

        if (ClaimOrForward(request))
            return;

        try {
            configureDialogs();

            if (request.mode == LaunchMode::Convert && !request.files.empty()) {
                ShowConversionWindow(request.files);
                return;
            }

            LaunchMainWindow(request);
        } catch (winrt::hresult_error const& ex) {
            logStartupFailure(ex.code(), ex.message());
            throw;
        } catch (std::exception const& ex) {
            logStartupFailure(E_FAIL, winrt::to_hstring(ex.what()));
            throw;
        }
    }

    // The installer hooks: do the registry work and report "handled" so the app
    // exits without showing any UI. Per user (HKCU), so no elevation is needed.
    bool App::HandleShellMaintenance(LaunchRequest const& request)
    {
        if (request.mode == LaunchMode::RegisterShell) {
            shellIntegration()->install();
            return true;
        }

        if (request.mode == LaunchMode::UnregisterShell) {
            shellIntegration()->uninstall();
            return true;
        }

        return false;
    }

    // Every normal start reconciles both footprints to the saved options: the
    // default-on toggles register on first run (no installer needed), a toggled-
    // off one is removed, and the command-aware verb self-heals if the exe moved.
    void App::EnsureShellIntegration()
    {
        ayzit::Settings::OAyzitSettings settings {
            L"OAyzitSettings", ayzit::Paths::userDataDirectory()};
        settings.load();

        const auto integration {shellIntegration()};
        integration->applyFileTypes(settings.isFileTypesRegistrationEnabled());
        integration->applyConvertVerb(settings.isConvertVerbRegistrationEnabled());
    }

    // The single-instance gate. The first process claims the channel and serves
    // all UI; every later launch hands its request to the owner and exits. An
    // unreachable owner (it is just shutting down) makes us inherit the channel
    // and serve the launch ourselves. Returns true when this process forwarded
    // and is exiting, false when it owns the channel and should build UI.
    bool App::ClaimOrForward(LaunchRequest const& request)
    {
        m_channel = std::make_unique<anka::System::Instance::OInstanceChannel>(L"InstanceChannelObject");
        if (m_channel->claim(channelName()))
            return false;

        // A restart must become the new owner, never forward to the outgoing
        // instance that spawned it (that would hand control to a dying process).
        if (request.mode == LaunchMode::Relaunch) {
            ClaimWhenFree();
            return false;
        }

        if (m_channel->send(channelName(), ayzit::Launch::encodePayload(request))) {
            Exit();
            return true;
        }

        // The owner vanished mid-send. Race to inherit the freed channel — but
        // honor who actually won. If a third launch claimed it first, our
        // re-claim fails; forwarding again (then exiting) is the only safe move.
        // Building UI without ownership would spawn a ghost window and silently
        // drop this request, so never fall through to the build-UI path here.
        if (m_channel->claim(channelName()))
            return false;

        m_channel->send(channelName(), ayzit::Launch::encodePayload(request));
        Exit();
        return true;
    }

    // Retry the claim while the predecessor still holds the mutex; it exits
    // moments after spawning us, so this resolves in well under a second.
    void App::ClaimWhenFree()
    {
        for (int attempt {0}; attempt < k_relaunchClaimAttempts; ++attempt) {
            if (m_channel->claim(channelName()))
                return;

            Sleep(k_relaunchClaimDelayMs);
        }
    }

    // The convert-only owner: open the conversion dialog standalone (no viewer),
    // and absorb the files of any later forwarded "Convert with Ayzıt" launch.
    void App::ShowConversionWindow(std::vector<std::wstring> const& files)
    {
        auto conversion {winrt::make_self<ConversionWindow>()};
        conversion->configure(files, nullptr);

        m_channel->onMessage([weak = conversion->get_weak()](std::wstring const& payload) {
            if (auto strong {weak.get()})
                deliverToConversion(*strong, ayzit::Launch::decodePayload(payload));
        });

        window = conversion.as<Window>();
        window.Activate();
    }

    // The normal owner: reconcile the shell footprints, show the viewer, listen for
    // forwarded launches, and open the model when one came along.
    void App::LaunchMainWindow(LaunchRequest const& request)
    {
        EnsureShellIntegration();

        auto main {winrt::make_self<MainWindow>()};
        ListenForInstances(main);

        window = main.as<Window>();
        window.Activate();

        if (request.mode == LaunchMode::OpenFile && !request.files.empty())
            main->openModelFile(winrt::hstring {request.files.front()});
    }

    // Forwarded launches land on the owning viewer: it decodes the payload and
    // either opens the model or routes a convert request to the conversion dialog.
    void App::ListenForInstances(winrt::com_ptr<MainWindow> const& main)
    {
        m_channel->onMessage([weak = main->get_weak()](std::wstring const& payload) {
            if (auto strong {weak.get()})
                strong->onInstanceMessage(payload);
        });
    }
}
