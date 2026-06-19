#pragma once

#include "App.xaml.g.h"
#include "LaunchRequest.hpp"

#include <memory>
#include <string>
#include <vector>

namespace anka::System::Instance { class IInstanceChannel; }

namespace winrt::Ayzit::implementation
{
    struct MainWindow;

    struct App : AppT<App>
    {
        App();
        ~App();

        void OnLaunched(Microsoft::UI::Xaml::LaunchActivatedEventArgs const&);

    private:
        // The installer hooks (--register-shell / --unregister-shell): do the
        // registry work and report "handled" so the app exits without any UI.
        bool HandleShellMaintenance(ayzit::Launch::LaunchRequest const& request);

        // The single-instance gate: the first process claims the channel and serves
        // the UI; every later launch (double-click, "Open with", per-file "Convert
        // with Ayzıt" spawns) hands its request to the owner and exits. A restart
        // waits for its predecessor to free the channel instead of forwarding.
        bool ClaimOrForward(ayzit::Launch::LaunchRequest const& request);
        void ClaimWhenFree();

        // A normal start: reconcile both shell footprints to the saved options,
        // which also self-heals the convert verb toward this executable.
        void EnsureShellIntegration();

        // Launch-mode UI branches: convert opens the conversion dialog (and absorbs
        // later forwarded convert files), the normal path shows the viewer.
        void ShowConversionWindow(std::vector<std::wstring> const& files);
        void LaunchMainWindow(ayzit::Launch::LaunchRequest const& request);
        void ListenForInstances(winrt::com_ptr<MainWindow> const& main);

        winrt::Microsoft::UI::Xaml::Window window{ nullptr };

        // The inter-instance mailbox: the first instance claims it and listens;
        // later "Convert with Ayzıt" processes hand their files over through it.
        std::unique_ptr<anka::System::Instance::IInstanceChannel> m_channel;
    };
}
