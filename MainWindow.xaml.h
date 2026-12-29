#pragma once

#include "MainWindow.g.h"
#include "IAyzitSettings.hpp"
#include "ISettingsPresenter.hpp"
#include "IShellIntegration.hpp"
#include "OAboutDialog.hpp"
#include "OSettingsDialog.hpp"
#include "SettingsState.hpp"
#include "framework/GUI/Transport/ITransportController.hpp"
#include "framework/GUI/Transport/ITimelineView.hpp"
#include "framework/GUI/DragDrop/IFileDropTarget.hpp"
#include "framework/Graphics/Model/Model.hpp"
#include "framework/Graphics/Camera/ICamera.hpp"
#include "framework/Graphics/Camera/IOrbitCamera.hpp"
#include "framework/Graphics/Camera/IFlyCamera.hpp"
#include "framework/System/Input/OFreeLookInput.hpp"
#include "OAyzitHudSource.hpp"
#include "framework/Graphics/Compositor/ORenderWorker.hpp"
#include "framework/GUI/Cursor/IHoverCursorController.hpp"
#include "framework/GUI/Cursor/CursorShape.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// Forward-declared so the window depends only on the dialog abstraction; the
// concrete service is pulled in by the .cpp.
namespace anka::GUI::Dialog { class IDialogService; }

// Forward-declared so the window can hold a raw pointer to the cursor host it owns
// (to hide / restore the cursor during free-look) without pulling its header here.
namespace winrt::Ayzit::implementation { struct OCursorHost; }

namespace winrt::Ayzit::implementation
{
    struct ConversionWindow;

    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow();

        // Collapse / expand the bottom control panel (near-fullscreen viewport).
        void OnTogglePanelClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);

        // Open a 3D model — the viewport empty-state is the open / drop target.
        winrt::fire_and_forget OnOpenModelClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);

        // Toolbar side clusters
        void OnConvertClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnOptionsClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnAboutClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);

        // Open a model from a shell launch ("Open with Ayzit" / "Convert with
        // Ayzit" / double-click). Public so App can route a launch request here.
        void openModelFile(winrt::hstring const& path);

        // A later Ayzıt process forwarded its launch over the instance channel:
        // convert requests open (or extend) the conversion dialog; an open request
        // brings this window forward and shows the model. Runs on the UI thread.
        void onInstanceMessage(std::wstring const& payload);

        // Animation transport
        void OnPrevAnimationClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnPlayPauseClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnNextAnimationClick(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);

        // Press-and-hold the 2× buttons to shuttle (fast-forward / rewind) at twice
        // the current speed until release. Driven by each button's own IsPressed
        // property — robust across release, capture loss and the pointer leaving the
        // button, and inherently limited to the primary (left) button.
        void OnRewindPressedChanged(Microsoft::UI::Xaml::DependencyObject const&, Microsoft::UI::Xaml::DependencyProperty const&);
        void OnForwardPressedChanged(Microsoft::UI::Xaml::DependencyObject const&, Microsoft::UI::Xaml::DependencyProperty const&);
        void OnAnimationSelectionChanged(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const&);
        void OnSpeedSelectionChanged(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const&);

        // Window-bounds persistence
        void OnAppWindowChanged(Microsoft::UI::Windowing::AppWindow const&, Microsoft::UI::Windowing::AppWindowChangedEventArgs const&);
        void OnWindowClosed(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::WindowEventArgs const&);
        void OnWindowActivated(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::WindowActivatedEventArgs const&);

        // 3D viewport (Direct3D 12 swap-chain panel) — sizing, render loop, input
        void OnViewportSizeChanged(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::SizeChangedEventArgs const&);
        void OnViewportScaleChanged(Microsoft::UI::Xaml::Controls::SwapChainPanel const&, Windows::Foundation::IInspectable const&);
        void OnRendering(Windows::Foundation::IInspectable const&, Windows::Foundation::IInspectable const&);
        void OnViewportPointerPressed(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const&);
        void OnViewportPointerMoved(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const&);
        void OnViewportPointerReleased(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const&);
        void OnViewportPointerCaptureLost(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const&);
        void OnViewportPointerExited(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const&);
        void OnViewportPointerWheel(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const&);

    private:

        // One entry the transport can scrub: the clip's name, the wall-clock length
        // the playhead crosses, and its frame detail (rate + total frames) so the
        // UE5-style timeline can rule the real frames the file ships.
        struct AnimationClip
        {
            std::wstring              name;
            std::chrono::milliseconds duration;
            double                    frameRate {30.0};
            double                    totalFrames {0.0};
        };

        std::unique_ptr<ayzit::Settings::IAyzitSettings> m_settings;

        // Options dialog MVP, built lazily on the first open and reused after:
        // a shell-integration coordinator over the shared registrar, the
        // presenter binding it to the settings store, and the dialog view.
        std::unique_ptr<ayzit::Shell::IShellIntegration>      m_shellIntegration;
        std::unique_ptr<ayzit::Settings::ISettingsPresenter>  m_settingsPresenter;
        std::unique_ptr<ayzit::GUI::Settings::OSettingsDialog> m_settingsDialog;

        // The About modal, built lazily on the first open and reused after. Its
        // run() coroutine outlives each show() call, so the window owns it.
        std::unique_ptr<ayzit::GUI::About::OAboutDialog> m_aboutDialog;

        // Last known "restored" window bounds, cached as the window moves/resizes
        // and persisted on close.
        int m_winX{ 170 };
        int m_winY{ 180 };
        int m_winW{ 1280 };
        int m_winH{ 720 };

        // Drives the animation timeline: a normalized playhead on a DispatcherTimer.
        // The window only feeds it durations and reflects its callbacks onto the
        // transport controls; the 3D animation clips will replace the seed presets.
        std::unique_ptr<anka::GUI::Transport::ITransportController> m_transport;

        // The UE5-style scrub bar over the active clip: it mirrors the transport's
        // playhead and seeks it back when the user drags. m_wasPlayingBeforeScrub
        // lets a drag pause playback and restore it on release.
        std::unique_ptr<anka::GUI::Transport::ITimelineView> m_timeline;
        bool                                                 m_wasPlayingBeforeScrub{ false };

        std::vector<AnimationClip> m_clips;
        std::chrono::milliseconds  m_duration{ 4000 };

        // The model animation the renderer poses each frame: an index into the
        // loaded model's animations, or -1 for the static bind pose (no clip, or a
        // model that ships none). Kept in step with the animation combo.
        int m_activeClip{ -1 };

        bool m_panelCollapsed{ false };

        // The currently loaded model (empty until one opens), kept ready for the
        // Direct3D 12 viewport, and the viewport's own file-drop target.
        anka::Graphics::Model::Model                          m_model;
        std::unique_ptr<anka::GUI::DragDrop::IFileDropTarget> m_dropTarget;

        // The loaded model's source file name, recorded on open (no dialog) so the
        // planned in-viewport info overlay can show it alongside m_model's stats.
        std::wstring m_modelName;

        // Stamps each LoadModel so overlapping opens apply in issue order, not decode-
        // completion order: a slower earlier decode that finishes last is dropped so it
        // can't overwrite the model the user actually opened last.
        std::uint64_t m_loadGeneration{ 0 };

        // The loading screen's state: when it came up (it stays a minimum time, so a small
        // model doesn't flash it), and whether it now only waits for the renderer to
        // present the adopted model's first frame.
        std::chrono::steady_clock::time_point m_loadingShownAt{};
        bool                                  m_awaitingFirstFrame{ false };

        // The conversion dialog this window owns while it is open: the projected
        // window kept alive for its modal lifetime, and the implementation pointer
        // used to feed it more sources. Both cleared when it closes.
        Microsoft::UI::Xaml::Window      m_conversionWindow {nullptr};
        winrt::com_ptr<ConversionWindow> m_conversion {nullptr};

        // The orbit (examine) camera the model is normally viewed through, and the
        // transient free-fly camera that takes over while the right button is held;
        // m_activeCamera points at whichever currently drives the rendered view.
        std::unique_ptr<anka::Graphics::Camera::IOrbitCamera> m_orbitCamera;
        std::unique_ptr<anka::Graphics::Camera::IFlyCamera>   m_freeCamera;
        anka::Graphics::Camera::ICamera*                      m_activeCamera {nullptr};
        std::unique_ptr<ayzit::Viewport::OAyzitHudSource>          m_hud;
        std::unique_ptr<anka::Graphics::Compositor::ORenderWorker> m_worker;

        // The mouse cursor over the window: a hover controller drives a hand over
        // clickable XAML controls, while the viewport's own hit-test feeds m_viewportCursor
        // (hand over the Direct2D caption / menu, move over the orbit area) through a
        // surface rule. Both write the one cursor host wrapping the window content.
        std::unique_ptr<anka::GUI::Cursor::IHoverCursorController> m_cursorController;
        anka::GUI::Cursor::CursorShape m_viewportCursor {anka::GUI::Cursor::CursorShape::Move};

        // The cursor host wrapping the window content (raw pointer; the visual tree owns
        // it for the window's life), so free-look can hide / restore the cursor directly.
        OCursorHost* m_cursorSink {nullptr};

        // First-person free-look (right-button hold): the Win32 keyboard / mouse session
        // that flies m_freeCamera, the active flag, a wheel-tuned speed multiplier, and a
        // steady-clock frame timer for frame-rate-independent motion.
        anka::System::Input::OFreeLookInput   m_freeLook;
        bool                                  m_freeLooking {false};
        float                                 m_freeLookSpeedScale {0.9f};
        std::chrono::steady_clock::time_point m_lastFrameTime {};
        bool                                  m_haveFrameTime {false};

        bool          m_windowActive {true};
        bool          m_vsyncEnabled {false};   // mirrors the saved [Viewport] vsync; applied to the render worker
        std::uint32_t m_viewportWidth {0};
        std::uint32_t m_viewportHeight {0};
        winrt::event_token                               m_renderingToken {};
        bool                                             m_viewportReady {false};
        bool                                             m_dragging {false};
        Windows::Foundation::Point                       m_lastPointer {};

        // The caption button a press landed on (press-then-release-on-the-same-button
        // semantics); None while orbiting or when no press is in flight.
        anka::Graphics::Overlay::CaptionButton           m_pressedCaption {anka::Graphics::Overlay::CaptionButton::None};

        // The viewport-controls menu (Direct2D Scene/View/Render) selection, loaded from
        // settings and applied to the camera / RenderView; plus the press in flight on a
        // menu element (header or item) and whether one is active.
        anka::Graphics::Overlay::VpState m_vpControls {};
        anka::Graphics::Overlay::VpHit   m_pressedControl {};
        bool                             m_controlPressing {false};

        // Construction helpers (keep the ctor a thin orchestrator)
        void ConfigureTitleBar();
        void ApplyWindowIcon();
        void RestoreWindowBounds();
        void WireWindowEvents();
        void InitializeTransport();
        void InitializeTimeline();
        void WireTransportShuttle();
        void InitializeControlState();
        void SeedSpeedChoices();
        void StartEmblemPulse();
        void ApplyStartupPreferences();

        // Collapse / expand the panel by animating its height (and the chevron).
        void AnimatePanel(bool collapse);

        // Window-bounds helpers
        bool IsRestoredOverlapped(Microsoft::UI::Windowing::AppWindowPresenter const& presenter) const;
        void CacheWindowBounds(Microsoft::UI::Windowing::AppWindow const& sender);
        Windows::Graphics::RectInt32 ClampToVisibleDisplay(Windows::Graphics::RectInt32 saved) const;

        // Transport glue
        void SelectAnimation(int index);
        double CurrentAnimationSeconds() const;
        anka::Graphics::Animation::PlaybackCue CurrentPlaybackCue() const;
        void ApplySelectedSpeed();
        void ReflectPlayState(anka::GUI::Transport::PlaybackStatus status);
        void SyncTimelineUi(double position);
        void PushTimelineRange(const AnimationClip& clip);
        anka::GUI::Transport::TimelineTheme BuildTimelineTheme() const;

        // Hold-to-shuttle + timeline scrubbing
        void UpdateShuttle(Microsoft::UI::Xaml::DependencyObject const& button, int direction);
        void BeginScrub();
        void EndScrub();

        // Options dialog wiring (MVP)
        void EnsureSettingsPresenter();
        void OnSettingsApplied(ayzit::Settings::SettingsApplyResult const& result);
        void ApplyAlwaysOnTop(bool enabled);
        void ApplyHudPreferences(bool showFps, bool showModelInfo);
        void ApplyVsyncPreference(bool enabled);
        void PromptRestart();
        void Relaunch();

        // Dialog presentation (themed + localized, via the framework service)
        anka::GUI::Dialog::IDialogService& dialogs();
        void ShowAbout();
        void OpenWebLink(std::wstring const& url);

        // Conversion dialog hosting: the in-app CONVERT button and forwarded
        // "Convert with Ayzıt" launches both open (or extend) one owned dialog.
        void OpenConversionWindowFor(std::vector<std::wstring> const& files);
        void RouteConvertRequest(std::vector<std::wstring> const& files);
        void OnConversionWindowClosed(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::WindowEventArgs const&);
        void BringToFront();
        void RestoreIfMinimized();

        // Model loading — the open picker and a viewport file-drop both funnel
        // through LoadModel, which decodes off the UI thread then applies on it.
        Windows::Foundation::IAsyncOperation<hstring> pickModelFile(HWND hwnd);
        winrt::fire_and_forget LoadModel(hstring path);
        void ApplyLoadedModel(anka::Graphics::Model::Model model, hstring const& path, std::uint64_t generation);
        void ShowLoadingScreen(hstring const& path);
        void HideLoadingScreen();
        void HideLoadingScreenWhenPresented();
        void OnModelDropped(const std::wstring& path);
        void InitializeDropTarget();

        // Persist the folder a model was opened from, so the next Open dialog
        // starts there. Stored in settings.ini as [Files] last_open_dir.
        void RememberOpenDirectory(winrt::hstring const& path);

        // Reflect a loaded model onto the UI
        void AdoptModel(hstring const& path);
        void PopulateAnimations(const anka::Graphics::Model::Model& model);
        void RefillAnimationCombo();
        void ReflectAnimationAvailability(bool hasAnimations);
        void StartOrParkPlayback();
        void RecordModelInfo(hstring const& path);
        static std::wstring BuildModelStats(const anka::Graphics::Model::Model& model);
        static std::wstring BuildTextureBreakdown(const anka::Graphics::Model::Model& model);
        void ReportLoadFailure(hstring const& path);
        void ReportOpenError();

        // Mouse-cursor wiring: wrap the window content in a cursor host, then drive its
        // shape from a hover controller (clickable XAML controls) + the viewport hit-test.
        void InitializeCursors();
        winrt::Ayzit::OCursorHost WrapContentInCursorHost();

        // 3D viewport helpers
        void InitializeViewport();
        void HookViewportPointer(Microsoft::UI::Xaml::Controls::SwapChainPanel const& panel);
        void UpdateViewportSize();
        void ResizeViewport(std::uint32_t width, std::uint32_t height, float scaleX, float scaleY);
        void ActivateViewport(std::uint32_t width, std::uint32_t height);
        void ReconfigureViewport(std::uint32_t width, std::uint32_t height);
        anka::Graphics::Renderer::RenderView CurrentView();
        void ApplyViewportControlsToView(anka::Graphics::Renderer::RenderView& view) const;
        void FillCameraSpot(anka::Graphics::Renderer::RenderView& view) const;
        DirectX::XMVECTOR SpotOffset(DirectX::XMVECTOR forward, float radius) const;
        DirectX::XMVECTOR SpotAimPoint(DirectX::XMVECTOR eye, DirectX::XMVECTOR look) const;
        void FillSpotTerms(anka::Graphics::Renderer::RenderView& view,
                           DirectX::XMVECTOR spotPos, DirectX::XMVECTOR aimPoint) const;
        void PushHudState();
        void BindSwapChain();
        void SetSwapChainScale(float scaleX, float scaleY);
        void StartRenderLoop();
        void StopRenderLoop();
        void HandleDeviceLoss();
        void UploadModelToRenderer();
        void FrameCameraToModel();
        void OrbitBy(float deltaX, float deltaY);
        void SetCamerasViewport(std::uint32_t width, std::uint32_t height);
        static std::uint32_t ScaledPixels(double dips, float scale);

        // First-person free-look (right-button hold): WASD + QE fly the camera while the
        // mouse turns it, returning to the untouched orbit view on release. The Win32
        // keyboard / mouse session lives in anka::System::Input::OFreeLookInput.
        bool TryBeginFreeLook(Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const& args);
        bool StartFreeLookIfRightHeld(Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const& args);
        void EnterFreeLook(Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const& args);
        void CancelOverlayGesture();
        void StopFlying();
        void EndFreeLook();
        bool IsRightButtonPress(Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const& args);
        void SeedFreeCameraFromActive();
        void UpdateFreeLook();
        void ApplyFreeLook(anka::System::Input::FreeLookSample const& sample, float dt);
        float FreeLookSpeed(bool boost) const;
        void AdjustFreeLookSpeed(int wheelDelta);
        float FrameDeltaSeconds();

        // Window caption buttons — rendered in Direct2D by the HUD, hit-tested here
        // over the swap-chain panel (no XAML caption).
        anka::Graphics::Overlay::CaptionButton CaptionAt(Windows::Foundation::Point const& point);
        void BeginCaptionPress(anka::Graphics::Overlay::CaptionButton button, Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const& args);
        void EndCaptionPress(Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const& args);
        void ExecuteCaption(anka::Graphics::Overlay::CaptionButton button);
        void ToggleMaximize();

        // Viewport controls (Direct2D Scene/View/Render menu) — painted by the HUD,
        // hit-tested here, and applied to the camera / RenderView / settings.
        anka::Graphics::Overlay::VpHit ControlAt(Windows::Foundation::Point const& point);
        bool PressOverlay(Windows::Foundation::Point const& point, Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const& args);
        void BeginOrbitOrTitle(Windows::Foundation::Point const& point, Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const& args);
        bool BeginControlPress(anka::Graphics::Overlay::VpHit const& hit, Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const& args);
        bool DismissOpenDropdown();
        void EndControlPress(Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const& args);
        void ResolveControlClick(anka::Graphics::Overlay::VpHit const& hit, anka::Graphics::Overlay::VpHit const& pressed);
        void ToggleControlDropdown(anka::Graphics::Overlay::VpHeader header);
        void CloseControlDropdown();
        void ApplyControlCommand(anka::Graphics::Overlay::VpItem item);
        void MutateControlState(anka::Graphics::Overlay::VpItem item);
        void SelectViewPreset(int preset);
        void ApplyViewPreset(int preset);
        void LeaveAxisViewForOrbit();
        void LoadViewportControls();
        void PersistViewportControls();
        void UpdateOverlayHover(Windows::Foundation::Point const& point);
        std::wstring ControlLabel(anka::Graphics::Overlay::VpItem item) const;

        Microsoft::UI::Windowing::OverlappedPresenter GetPresenter();
        HWND getHWND() const;
    };
}

namespace winrt::Ayzit::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
