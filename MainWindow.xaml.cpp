#include "pch.h"
#include "MainWindow.xaml.h"
#include "OAyzitSettings.hpp"
#include "OSettingsPresenter.hpp"
#include "OShellIntegration.hpp"
#include "OSettingsDialog.hpp"
#include "OCursorHost.h"
#include "ConversionWindow.xaml.h"
#include "LaunchRequest.hpp"
#include "LocalizedDialog.hpp"
#include "ModelFormats.hpp"
#include "AyzitPaths.hpp"
#include "AyzitLinks.hpp"
#include "framework/GUI/Transport/OTransportController.hpp"
#include "framework/GUI/Transport/OTimelineView.hpp"
#include "framework/GUI/Dialog/ODialogService.hpp"
#include "framework/GUI/DragDrop/OFileDropTarget.hpp"
#include "framework/GUI/Cursor/OHoverCursorController.hpp"
#include "framework/GUI/Cursor/OClickableCursorRule.hpp"
#include "framework/GUI/Cursor/OSurfaceCursorRule.hpp"
#include "framework/Core/IO/FilePicker/OFilePicker.hpp"
#include "framework/Core/Localization/OLocalizationService.hpp"
#include "framework/System/Shell/OLinkOpener.hpp"
#include "framework/System/Shell/OShellRegistrar.hpp"
#include "framework/System/Window/WindowIcon.hpp"
#include "framework/System/Window/WindowPlacement.hpp"
#include "framework/Graphics/Model/OModelFileReader.hpp"
#include "framework/Graphics/Model/ModelInfoText.hpp"
#include "framework/Graphics/Renderer/O3DRenderer.hpp"
#include "framework/Graphics/Renderer/RenderView.hpp"
#include "framework/Graphics/Compositor/OD2DCompositor.hpp"
#include "framework/Graphics/D3D12/OD3D12Context.hpp"
#include "framework/Graphics/Camera/OOrbitCamera.hpp"
#include "framework/Graphics/Camera/OFlyCamera.hpp"
#include "framework/System/Input/OFreeLookInput.hpp"

#include <wil/com.h>
#include <wil/resource.h>

#include <winrt/Microsoft.UI.Input.h>
#include <winrt/Windows.Graphics.h>
#include <winrt/Windows.UI.h>

#include <microsoft.ui.xaml.media.dxinterop.h>
#include <dxgi1_6.h>
#include <DirectXMath.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <vector>
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

namespace winrt
{
   using namespace Microsoft::UI::Xaml;
   using namespace Microsoft::UI::Xaml::Controls;
   using namespace Microsoft::UI::Xaml::Controls::Primitives;
   using namespace Microsoft::UI::Xaml::Input;
   using namespace Microsoft::UI::Xaml::Media;
   using namespace Microsoft::UI::Xaml::Media::Animation;
   using namespace Microsoft::UI::Windowing;
   using namespace Windows::Foundation;
}

using namespace winrt;

using anka::Core::Localization::OLocalizationService;
using anka::GUI::Dialog::DialogSeverity;
using anka::GUI::Dialog::IDialogService;
using anka::GUI::Dialog::ODialogService;
using anka::GUI::Transport::OTransportController;
using anka::GUI::Transport::OTimelineView;
using anka::GUI::Transport::PlaybackStatus;
using anka::GUI::Transport::TimelineRange;
using anka::GUI::Transport::TimelineTheme;
using anka::GUI::DragDrop::OFileDropTarget;
using anka::GUI::Cursor::CursorShape;
using anka::GUI::Cursor::ICursorRule;
using anka::GUI::Cursor::OClickableCursorRule;
using anka::GUI::Cursor::OSurfaceCursorRule;
using anka::GUI::Cursor::OHoverCursorController;
using anka::Graphics::Model::Model;
using anka::Graphics::Model::OModelFileReader;
using anka::Graphics::Renderer::O3DRenderer;
using anka::Graphics::Renderer::RenderView;
using anka::Graphics::Compositor::OD2DCompositor;
using anka::Graphics::Compositor::ORenderWorker;
using anka::Graphics::D3D12::OD3D12Context;
using anka::Graphics::Camera::OOrbitCamera;
using anka::Graphics::Camera::OFlyCamera;
using anka::Graphics::Camera::StandardView;
using anka::System::Input::FreeLookSample;
using anka::Graphics::Overlay::CaptionButton;
using anka::Graphics::Overlay::VpHeader;
using anka::Graphics::Overlay::VpItem;
using anka::Graphics::Overlay::VpHit;
using anka::Graphics::Overlay::VpState;
using ayzit::Viewport::OAyzitHudSource;
using ayzit::GUI::showLocalizedMessage;
using ayzit::Settings::SettingsApplyResult;

namespace ModelInfoText = anka::Graphics::Model::ModelInfoText;

namespace
{
   using anka::Graphics::Model::TextureSlot;

   // Pack an ARGB literal into a WinRT color (the timeline theme is built from the
   // panel's navy "Gece Mavisi" palette as raw hex, mirroring the XAML brushes).
   winrt::Windows::UI::Color Argb(uint8_t a, uint8_t r, uint8_t g, uint8_t b)
   {
      return {a, r, g, b};
   }

   // The PBR texture slots in display order, each paired with the localization key for
   // its HUD label, so the model-info overlay can itemize base-color / normal / metallic-
   // roughness / ... maps instead of a bare texture count.
   constexpr std::pair<TextureSlot, const wchar_t*> k_textureSlotLabels[] {
      {TextureSlot::BaseColor,         L"HudFieldTexBaseColor"},
      {TextureSlot::Normal,            L"HudFieldTexNormal"},
      {TextureSlot::MetallicRoughness, L"HudFieldTexMetalRough"},
      {TextureSlot::Emissive,          L"HudFieldTexEmissive"},
      {TextureSlot::Occlusion,         L"HudFieldTexOcclusion"},
      {TextureSlot::Height,            L"HudFieldTexHeight"},
   };

   // Helper: milliseconds -> WinUI Duration
   winrt::Microsoft::UI::Xaml::Duration MS(int64_t ms)
   {
      return winrt::Microsoft::UI::Xaml::Duration {
         winrt::Windows::Foundation::TimeSpan {ms * 10'000LL}};
   }

   // Append one breathing animation (from->to, ease-in-out) to a shared, auto-
   // reversing storyboard — used for the emblem gem's scale and its halo's glow.
   void addPulse(const winrt::Storyboard& storyboard, const winrt::DependencyObject& target,
                 const winrt::hstring& property, double from, double to)
   {
      auto anim = winrt::DoubleAnimation {};
      anim.From(from);
      anim.To(to);
      anim.Duration(MS(2200));

      auto ease = winrt::SineEase {};
      ease.EasingMode(winrt::EasingMode::EaseInOut);
      anim.EasingFunction(ease);

      winrt::Storyboard::SetTarget(anim, target);
      winrt::Storyboard::SetTargetProperty(anim, property);
      storyboard.Children().Append(anim);
   }

   // Append a one-shot ease-out tween (To only) to a storyboard. Layout properties
   // (Height) need EnableDependentAnimation; transforms (Angle) do not.
   void addEased(const winrt::Storyboard& storyboard, const winrt::DependencyObject& target,
                 const winrt::hstring& property, double to, int ms, bool dependent)
   {
      auto anim = winrt::DoubleAnimation {};
      anim.EnableDependentAnimation(dependent);
      anim.To(to);
      anim.Duration(MS(ms));

      auto ease = winrt::CubicEase {};
      ease.EasingMode(winrt::EasingMode::EaseOut);
      anim.EasingFunction(ease);

      winrt::Storyboard::SetTarget(anim, target);
      winrt::Storyboard::SetTargetProperty(anim, property);
      storyboard.Children().Append(anim);
   }

   // Decode a model off the UI thread, never throwing: any failure (a corrupt
   // file, a texture WIC rejects) collapses to an empty Model, which the UI then
   // reports as "couldn't open" rather than terminating the process. WIC needs
   // COM on this thread-pool thread, set up for the read and torn down after.
   anka::Graphics::Model::Model readModelOffThread(const std::wstring& path)
   {
      auto comInit = wil::CoInitializeEx_failfast(COINIT_MULTITHREADED);

      try {
         return anka::Graphics::Model::OModelFileReader::getInstance().read(path);
      } catch (...) {
         return {};
      }
   }

   int vpIndex(VpItem item) { return static_cast<int>(item); }
   bool isViewItem(VpItem item) { return item >= VpItem::ViewPerspective && item <= VpItem::ViewBottom; }
   bool isShadingItem(VpItem item) { return item >= VpItem::ShadeLit && item <= VpItem::ShadeLightingOnly; }

   // The settings-order view preset (0 Perspective .. 5 Bottom) mapped to the camera's
   // standard view. Front is unused by the menu (the user's View list omits it).
   StandardView viewPresetFor(int preset)
   {
      constexpr StandardView k_views[6] {StandardView::Perspective, StandardView::Top, StandardView::Back,
                                         StandardView::Left, StandardView::Right, StandardView::Bottom};

      return k_views[(preset >= 0 && preset < 6) ? preset : 0];
   }

   // The localized-name resource key for each menu item, shown in the hover label strip.
   const wchar_t* controlLabelKey(VpItem item)
   {
      switch (item) {
         case VpItem::ShowGrid:          return L"VpShowGrid";
         case VpItem::ShowSkybox:        return L"VpShowSkybox";
         case VpItem::ViewPerspective:   return L"VpPerspective";
         case VpItem::ViewTop:           return L"VpTop";
         case VpItem::ViewBack:          return L"VpBack";
         case VpItem::ViewLeft:          return L"VpLeft";
         case VpItem::ViewRight:         return L"VpRight";
         case VpItem::ViewBottom:        return L"VpBottom";
         case VpItem::ShadeLit:          return L"VpLit";
         case VpItem::ShadeUnlit:        return L"VpUnlit";
         case VpItem::ShadeLightingOnly: return L"VpLightingOnly";
         case VpItem::FillSolid:         return L"VpSolid";
         case VpItem::FillWireframe:     return L"VpWireframe";
         case VpItem::FillPoint:         return L"VpPoint";
         default:                        return L"";
      }
   }
}

namespace winrt::Ayzit::implementation
{
   MainWindow::MainWindow()
   {
      InitializeComponent();
      ConfigureTitleBar();
      ApplyWindowIcon();
      RestoreWindowBounds();
      WireWindowEvents();
      InitializeTransport();
      InitializeControlState();
      InitializeDropTarget();
      InitializeViewport();
      InitializeCursors();
      ApplyStartupPreferences();
   }

   // ── Construction ───────────────────────────────────────────────────────────

   // Strip the DWM caption while keeping the resize border: ExtendsContentIntoTitleBar
   // only extends content (DWM still paints its own min/max/close), so SetBorderAndTitleBar
   // removes the whole non-client title bar — leaving the bare viewport, over which the
   // Direct2D-rendered min/max/close buttons float (drawn by the HUD, hit-tested via the
   // SwapChainPanel). Extending is still needed so SetTitleBar can register the drag region.
   void MainWindow::ConfigureTitleBar()
   {
      GetPresenter().SetBorderAndTitleBar(true, false);
      ExtendsContentIntoTitleBar(true);
      SetTitleBar(TitleBarDragArea());
   }

   // WinUI desktop windows do not inherit the executable's embedded icon, so the
   // taskbar button and Alt+Tab entry show a blank placeholder. Push the icon
   // (resource id 1, embedded via Ayzit.rc) onto the window via WM_SETICON.
   void MainWindow::ApplyWindowIcon()
   {
      anka::System::Window::applyExecutableIcon(getHWND());
   }

   void MainWindow::RestoreWindowBounds()
   {
      m_settings = std::make_unique<ayzit::Settings::OAyzitSettings>(
         L"OAyzitSettings", ayzit::Paths::userDataDirectory());
      m_settings->load();

      m_winX = m_settings->getMainWindowPosX();
      m_winY = m_settings->getMainWindowPosY();
      m_winW = m_settings->getMainWindowClientWidth();
      m_winH = m_settings->getMainWindowClientHeight();

      // Clamp to a connected display first: under custom chrome (no DWM caption) a window
      // restored onto an unplugged monitor's old coordinates has no grabbable title strip,
      // so it would be stuck off-screen. Keep it on a visible work area.
      const auto bounds = ClampToVisibleDisplay({m_winX, m_winY, m_winW, m_winH});
      m_winX = bounds.X; m_winY = bounds.Y; m_winW = bounds.Width; m_winH = bounds.Height;
      AppWindow().MoveAndResize(bounds);
   }

   // Restore the saved rect verbatim — exactly where the window was left, on whatever
   // monitor that is — and only pull it back on-screen if it has been stranded fully off
   // every display (a monitor unplugged since close), which under custom chrome would
   // leave no grabbable edge. AppWindow bounds are physical pixels, the same space the
   // Win32 monitor query uses, so the values round-trip with no conversion.
   Windows::Graphics::RectInt32 MainWindow::ClampToVisibleDisplay(Windows::Graphics::RectInt32 saved) const
   {
      const anka::System::Window::WindowRect fitted {anka::System::Window::ensureOnVisibleMonitor(
         {saved.X, saved.Y, saved.Width, saved.Height})};

      return {fitted.x, fitted.y, fitted.width, fitted.height};
   }

   // AppWindow().Closing does NOT fire for a programmatic Window.Close() (the only
   // way this window closes, having no system close button), so we cache bounds as
   // they change and persist them in Window.Closed, which fires for every path.
   void MainWindow::WireWindowEvents()
   {
      AppWindow().Changed({this, &MainWindow::OnAppWindowChanged});
      Closed({this, &MainWindow::OnWindowClosed});
      Activated({this, &MainWindow::OnWindowActivated});
   }

   void MainWindow::InitializeTransport()
   {
      m_transport = std::make_unique<OTransportController>(L"AyzitTransport");
      m_transport->onPositionChanged([this](double position) { SyncTimelineUi(position); });
      m_transport->onStatusChanged([this](PlaybackStatus status) { ReflectPlayState(status); });

      InitializeTimeline();
      WireTransportShuttle();
   }

   // Build the UE5-style scrub bar over the transport: it mirrors the playhead
   // (setPosition each tick) and, when dragged, seeks the transport back — pausing
   // playback for the drag so the clock and the drag don't fight, then restoring it.
   void MainWindow::InitializeTimeline()
   {
      m_timeline = std::make_unique<OTimelineView>(L"AyzitTimeline");
      m_timeline->attach(TimelineCanvas());
      m_timeline->setTheme(BuildTimelineTheme());

      m_timeline->onSeek([this](double position) { m_transport->seek(position); });
      m_timeline->onScrubStateChanged([this](bool active) { if (active) BeginScrub(); else EndScrub(); });
   }

   // Watch each 2× button's own IsPressed: held -> shuttle at ±2× the current speed,
   // released (or capture lost) -> back to the prior play state. Using the button's
   // pressed state keeps the hold robust without fighting ButtonBase's input handling.
   void MainWindow::WireTransportShuttle()
   {
      using winrt::Microsoft::UI::Xaml::Controls::Primitives::ButtonBase;

      RewindBtn().RegisterPropertyChangedCallback(ButtonBase::IsPressedProperty(), {this, &MainWindow::OnRewindPressedChanged});
      ForwardBtn().RegisterPropertyChangedCallback(ButtonBase::IsPressedProperty(), {this, &MainWindow::OnForwardPressedChanged});
   }

   // The timeline's palette, drawn from the panel's navy "Gece Mavisi" tokens so the
   // scrub bar reads as part of the control panel (recessed well, icy-cyan playhead
   // and elapsed fill, an azure current-frame flag).
   TimelineTheme MainWindow::BuildTimelineTheme() const
   {
      return {
         Argb(0xFF, 0x07, 0x0D, 0x1A),   // well — PanelSurfaceSunk
         Argb(0x66, 0x5C, 0x7F, 0xAE),   // wellBorder
         Argb(0x33, 0x5F, 0xD0, 0xE6),   // gridline — accent, faint
         Argb(0x99, 0x9D, 0xB2, 0xCC),   // tick — PanelTextDim
         Argb(0xFF, 0xA9, 0xE3, 0xF0),   // tickMajor — accent, deep
         Argb(0xFF, 0x9D, 0xB2, 0xCC),   // label — PanelTextDim
         Argb(0x40, 0x5F, 0xD0, 0xE6),   // playedFill — accent, ~25%
         Argb(0xFF, 0xA9, 0xE3, 0xF0),   // playhead — accent, deep
         Argb(0xFF, 0x1B, 0x57, 0xA6),   // flagFill — azure
         Argb(0xFF, 0xA9, 0xE3, 0xF0),   // flagBorder
         Argb(0xFF, 0xF2, 0xFB, 0xFF),   // flagText — PanelOnAccent
      };
   }

   void MainWindow::InitializeControlState()
   {
      SeedSpeedChoices();
      ReflectPlayState(PlaybackStatus::Stopped);
      ReflectAnimationAvailability(false);   // nothing to animate until a model loads
      StartEmblemPulse();
   }

   // Seed the speed choices (they persist across models) and select 1.0×. The
   // animation list stays empty and the transport stays grayed until a model is
   // opened, so no placeholder clips sit unreachable behind the disabled panel.
   void MainWindow::SeedSpeedChoices()
   {
      for (auto label : {L"0.25×", L"0.5×", L"1.0×", L"1.5×", L"2.0×"})
         SpeedCombo().Items().Append(box_value(hstring {label}));

      SpeedCombo().SelectedIndex(2);
   }

   // Carry the saved options into the live window once everything is built:
   // always-on-top onto the presenter, the two HUD overlays onto the HUD source.
   // The shell associations are reconciled by App at launch, not here.
   void MainWindow::ApplyStartupPreferences()
   {
      ApplyAlwaysOnTop(m_settings->isAlwaysOnTopEnabled());
      ApplyHudPreferences(m_settings->isShowFpsEnabled(), m_settings->isShowModelInfoEnabled());
      ApplyVsyncPreference(m_settings->isVsyncEnabled());   // caches it; the worker adopts it on bring-up
      LoadViewportControls();
   }

   // The emblem gem breathes while its halo glows in phase — a slow, warm pulse
   // (a glow, not a blink), running forever independent of input.
   void MainWindow::StartEmblemPulse()
   {
      auto storyboard = Storyboard {};
      storyboard.AutoReverse(true);
      storyboard.RepeatBehavior(RepeatBehaviorHelper::Forever());

      addPulse(storyboard, EmblemCoreScale(), L"ScaleX", 1.0, 1.22);
      addPulse(storyboard, EmblemCoreScale(), L"ScaleY", 1.0, 1.22);
      addPulse(storyboard, EmblemHalo(), L"Opacity", 0.2, 0.45);

      storyboard.Begin();
   }

   // ── Window controls ──────────────────────────────────────────────────────────

   void MainWindow::ExecuteCaption(CaptionButton button)
   {
      m_hud->setCaptionHover(CaptionButton::None);   // the action moves/hides the button; drop stale hover

      switch (button) {
         case CaptionButton::Minimize: GetPresenter().Minimize(); break;
         case CaptionButton::Maximize: ToggleMaximize();          break;
         case CaptionButton::Close:    Close();                   break;
         default: break;
      }
   }

   void MainWindow::ToggleMaximize()
   {
      auto presenter = GetPresenter();
      if (presenter.State() == OverlappedPresenterState::Maximized)
         presenter.Restore();
      else
         presenter.Maximize();
   }

   void MainWindow::OnTogglePanelClick(IInspectable const&, RoutedEventArgs const&)
   {
      m_panelCollapsed = !m_panelCollapsed;
      AnimatePanel(m_panelCollapsed);
   }

   // Slide the panel's height between full and zero (the * viewport row absorbs
   // the change) and flip the chevron to point the way the panel will move.
   void MainWindow::AnimatePanel(bool collapse)
   {
      auto storyboard = Storyboard {};
      addEased(storyboard, ToolbarGrid(), L"Height", collapse ? 0.0 : 108.0, 280, true);
      addEased(storyboard, PanelToggleRotate(), L"Angle", collapse ? 180.0 : 0.0, 280, false);
      storyboard.Begin();
   }

   void MainWindow::OnAppWindowChanged(Microsoft::UI::Windowing::AppWindow const& sender,
                                       Microsoft::UI::Windowing::AppWindowChangedEventArgs const& args)
   {
      if (!args.DidPositionChange() && !args.DidSizeChange())
         return;

      if (IsRestoredOverlapped(sender.Presenter()))
         CacheWindowBounds(sender);
   }

   // True only for a normal (non-fullscreen, non-minimized) overlapped window. A
   // minimized window reports off-screen (-32000) coordinates; both are skipped
   // so the last good restored bounds survive.
   bool MainWindow::IsRestoredOverlapped(AppWindowPresenter const& presenter) const
   {
      if (presenter.Kind() != AppWindowPresenterKind::Overlapped)
         return false;

      return presenter.as<OverlappedPresenter>().State() != OverlappedPresenterState::Minimized;
   }

   void MainWindow::CacheWindowBounds(Microsoft::UI::Windowing::AppWindow const& sender)
   {
      const auto position = sender.Position();
      const auto size = sender.Size();

      m_winX = position.X;
      m_winY = position.Y;
      m_winW = size.Width;
      m_winH = size.Height;
   }

   void MainWindow::OnWindowClosed(IInspectable const&, WindowEventArgs const&)
   {
      // Stop drawing and drain the GPU before the swap chain's surface goes away.
      StopRenderLoop();
      if (m_worker)
         m_worker->stop();   // join the render worker before any GPU teardown
      OD2DCompositor::getInstance().deinitialize();   // tear down 11-on-12 before the D3D12 context
      O3DRenderer::getInstance().deinitialize();

      // Re-read first so a hand-edit between launch and close is not clobbered,
      // then write back the latest bounds.
      m_settings->load();

      m_settings->setMainWindowPosX(m_winX);
      m_settings->setMainWindowPosY(m_winY);
      m_settings->setMainWindowClientWidth(m_winW);
      m_settings->setMainWindowClientHeight(m_winH);
      m_settings->save();
   }

   // The window's active state gates both the render worker and the animation clock:
   // minimising / losing focus parks the worker (renders nothing, saving power) and
   // freezes the timeline (it resumes where it left off, not jumped ahead) until the
   // window is active again.
   void MainWindow::OnWindowActivated(IInspectable const&, WindowActivatedEventArgs const& args)
   {
      m_windowActive = args.WindowActivationState() != WindowActivationState::Deactivated;
      if (!m_windowActive)
         EndFreeLook();   // losing focus drops the mouse grab so keys/cursor aren't stuck

      if (m_transport)
         m_windowActive ? m_transport->resume() : m_transport->suspend();

      if (m_worker)
         m_worker->setWindowActive(m_windowActive);
   }

   // ── Open a model ─────────────────────────────────────────────────────────────

   winrt::fire_and_forget MainWindow::OnOpenModelClick(IInspectable const&, RoutedEventArgs const&)
   {
      auto lifetime {get_strong()};   // keep the window alive across the co_await

      // This is a fire-and-forget handler: an escaping exception would terminate
      // the process, so the picker is guarded and any failure becomes a dialog.
      try {
         const hstring path {co_await pickModelFile(getHWND())};
         if (!path.empty())
            LoadModel(path);   // LoadModel manages its own threading
      } catch (const winrt::hresult_error&) {
         ReportOpenError();
      }
   }

   // ── Toolbar side clusters ────────────────────────────────────────────────────

   // Convert is meaningful only when a model is on screen; otherwise tell the user
   // to open one first rather than launching an empty dialog. The window converts
   // the loaded model's own source file (re-imported by the engine), so a model
   // must be loaded for its sourcePath to point at something.
   void MainWindow::OnConvertClick(IInspectable const&, RoutedEventArgs const&)
   {
      if (m_model.empty()) {
         showLocalizedMessage(dialogs(), L"ConvertNoModelTitle", L"ConvertNoModelMessage", DialogSeverity::Information);
         return;
      }

      OpenConversionWindowFor({m_model.sourcePath});
   }

   void MainWindow::OnOptionsClick(IInspectable const&, RoutedEventArgs const&)
   {
      EnsureSettingsPresenter();

      m_settingsDialog->show(Content().XamlRoot(), {
         .onApplied = [this](SettingsApplyResult const& result) { OnSettingsApplied(result); }});
   }

   // Lazy MVP wiring: a shell-integration coordinator over the shared registrar,
   // the presenter binding it to this window's settings store, and the dialog
   // view. Built once and reused for every open. The coordinator is built first
   // so it outlives the presenter that holds a reference to it.
   void MainWindow::EnsureSettingsPresenter()
   {
      if (m_settingsPresenter)
         return;

      m_shellIntegration = std::make_unique<ayzit::Shell::OShellIntegration>(
         anka::System::Shell::OShellRegistrar::getInstance());
      m_settingsPresenter = std::make_unique<ayzit::Settings::OSettingsPresenter>(
         *m_settings, *m_shellIntegration);
      m_settingsDialog = std::make_unique<ayzit::GUI::Settings::OSettingsDialog>(*m_settingsPresenter);
   }

   // Always-on-top and the HUD overlays land immediately; a language change only
   // takes effect on the next start, so the user is offered a restart right away.
   void MainWindow::OnSettingsApplied(SettingsApplyResult const& result)
   {
      ApplyAlwaysOnTop(result.alwaysOnTop);
      ApplyHudPreferences(result.showFps, result.showModelInfo);
      ApplyVsyncPreference(result.vsync);

      if (result.languageChanged)
         PromptRestart();
   }

   void MainWindow::ApplyAlwaysOnTop(bool enabled)
   {
      GetPresenter().IsAlwaysOnTop(enabled);
   }

   void MainWindow::ApplyHudPreferences(bool showFps, bool showModelInfo)
   {
      m_hud->setShowFps(showFps);
      m_hud->setShowModelInfo(showModelInfo);
   }

   // VSYNC sets the compositor's present sync interval: on, the render thread's Present(1)
   // blocks to the vertical blank and paces the whole loop to the refresh; off, it free-runs.
   // Cached so the next viewport bring-up (ActivateViewport) re-applies it to a fresh compositor.
   void MainWindow::ApplyVsyncPreference(bool enabled)
   {
      m_vsyncEnabled = enabled;
      OD2DCompositor::getInstance().setVsync(enabled);
   }

   void MainWindow::PromptRestart()
   {
      auto lifetime {get_strong()};   // keep the window alive until the user answers

      const OLocalizationService& loc {OLocalizationService::getInstance()};
      dialogs().askQuestion(
         {loc.text(L"SettingsRestartTitle"), loc.text(L"SettingsRestartMessage"), DialogSeverity::Question},
         [lifetime] { lifetime->Relaunch(); });
   }

   // Start a fresh process — it reads the newly saved language on boot — then bow
   // out. Ayzıt is single-instance, so the successor is passed --relaunch: that
   // tells it to wait for this process to free the instance channel and seize it,
   // rather than forwarding to (and being discarded by) the dying predecessor.
   void MainWindow::Relaunch()
   {
      // Grow the buffer until the path fits: a fixed MAX_PATH buffer truncates a long-path
      // exe location (deep OneDrive / nested folders), so the relaunch would point at a
      // bogus path and silently fail. A full buffer signals truncation; double and retry.
      std::wstring exePath(MAX_PATH, L'\0');
      DWORD len {GetModuleFileNameW(nullptr, exePath.data(), static_cast<DWORD>(exePath.size()))};
      while (len >= exePath.size()) {
         exePath.resize(exePath.size() * 2);
         len = GetModuleFileNameW(nullptr, exePath.data(), static_cast<DWORD>(exePath.size()));
      }
      exePath.resize(len);

      const std::wstring relaunchArg {ayzit::Launch::k_relaunchArg};
      ShellExecuteW(nullptr, L"open", exePath.c_str(), relaunchArg.c_str(), nullptr, SW_SHOWNORMAL);
      Close();
   }

   void MainWindow::OnAboutClick(IInspectable const&, RoutedEventArgs const&)
   {
      ShowAbout();
   }

   // ── Animation transport ──────────────────────────────────────────────────────

   void MainWindow::OnPlayPauseClick(IInspectable const&, RoutedEventArgs const&)
   {
      m_transport->togglePlayPause();
   }

   void MainWindow::OnPrevAnimationClick(IInspectable const&, RoutedEventArgs const&)
   {
      const int count = static_cast<int>(m_clips.size());
      if (count == 0)
         return;

      const int current = AnimationCombo().SelectedIndex();
      AnimationCombo().SelectedIndex((current - 1 + count) % count);
   }

   void MainWindow::OnNextAnimationClick(IInspectable const&, RoutedEventArgs const&)
   {
      const int count = static_cast<int>(m_clips.size());
      if (count == 0)
         return;

      const int current = AnimationCombo().SelectedIndex();
      AnimationCombo().SelectedIndex((current + 1) % count);
   }

   void MainWindow::OnRewindPressedChanged(DependencyObject const& sender, DependencyProperty const&)
   {
      UpdateShuttle(sender, -1);   // negative rate -> rewind
   }

   void MainWindow::OnForwardPressedChanged(DependencyObject const& sender, DependencyProperty const&)
   {
      UpdateShuttle(sender, +1);   // positive rate -> fast-forward
   }

   // While the button is held, jog at twice the selected speed in 'direction'; on
   // release, hand back to the transport's remembered play state.
   void MainWindow::UpdateShuttle(DependencyObject const& button, int direction)
   {
      const bool pressed {button.as<Controls::Primitives::ButtonBase>().IsPressed()};

      if (pressed)
         m_transport->beginShuttle(direction * 2.0 * m_transport->speed());
      else
         m_transport->endShuttle();
   }

   void MainWindow::OnAnimationSelectionChanged(IInspectable const&, SelectionChangedEventArgs const&)
   {
      SelectAnimation(AnimationCombo().SelectedIndex());
   }

   void MainWindow::OnSpeedSelectionChanged(IInspectable const&, SelectionChangedEventArgs const&)
   {
      ApplySelectedSpeed();
   }

   // Point the transport at the selected preset's length, rewind to the start, and
   // route the renderer at the matching model clip (or -1 when the model ships no
   // animation, so it holds the bind pose).
   void MainWindow::SelectAnimation(int index)
   {
      if (index < 0 || index >= static_cast<int>(m_clips.size()))
         return;

      m_activeClip = index < static_cast<int>(m_model.animations.size()) ? index : -1;
      m_duration = m_clips[index].duration;
      m_transport->setDuration(m_duration);
      PushTimelineRange(m_clips[index]);
      m_transport->seek(0.0);
   }

   // Hand the clip's real frame detail to the timeline so its ruler counts the
   // file's own frames (durationTicks at ticksPerSecond), not an opaque 0..1 bar.
   // A clip that reports no frame count falls back to its length × rate, so any
   // real animation still gets a ruler — and tick-based rates (glTF/COLLADA
   // arrive in millisecond ticks) are re-sliced to a readable display rate.
   void MainWindow::PushTimelineRange(const AnimationClip& clip)
   {
      const double seconds {static_cast<double>(clip.duration.count()) / 1000.0};
      const double frames {clip.totalFrames >= 1.0 ? clip.totalFrames : std::round(seconds * clip.frameRate)};

      m_timeline->setRange(anka::GUI::Transport::makeDisplayRange(seconds, clip.frameRate, frames));
   }

   // The playback head in seconds into the active clip: the transport's normalized
   // position scaled by the clip length. The renderer loops it to the clip itself.
   double MainWindow::CurrentAnimationSeconds() const
   {
      const double lengthSeconds = static_cast<double>(m_duration.count()) / 1000.0;
      return m_transport->position() * lengthSeconds;
   }

   // The playhead plus its current pace, stamped with this instant. The render thread carries
   // it on by itself, so the model moves on every frame it draws and at the file's own speed,
   // even when this thread is late with the next update.
   anka::Graphics::Animation::PlaybackCue MainWindow::CurrentPlaybackCue() const
   {
      return {m_activeClip, CurrentAnimationSeconds(), m_transport->rate(), std::chrono::steady_clock::now()};
   }

   void MainWindow::ApplySelectedSpeed()
   {
      constexpr std::array<double, 5> speeds {0.25, 0.5, 1.0, 1.5, 2.0};
      const int index = SpeedCombo().SelectedIndex();

      if (index >= 0 && index < static_cast<int>(speeds.size()))
         m_transport->setSpeed(speeds[index]);
   }

   // Mirror the transport's play state onto the toggle: checked + pause glyph while
   // playing, unchecked + play glyph otherwise.
   void MainWindow::ReflectPlayState(PlaybackStatus status)
   {
      const bool playing {status == PlaybackStatus::Playing};
      PlayPauseBtn().IsChecked(playing);
      PlayPauseIcon().Glyph(playing ? L"" : L"");
   }

   // Mirror a transport tick onto the timeline's playhead.
   void MainWindow::SyncTimelineUi(double position)
   {
      m_timeline->setPosition(position);
   }

   // A timeline drag begins: pause so the clock doesn't fight the scrub, but
   // remember whether it was playing so the release can resume it.
   void MainWindow::BeginScrub()
   {
      m_wasPlayingBeforeScrub = (m_transport->status() == PlaybackStatus::Playing);
      m_transport->pause();
   }

   void MainWindow::EndScrub()
   {
      if (m_wasPlayingBeforeScrub)
         m_transport->play();
   }

   // ── Dialogs ──────────────────────────────────────────────────────────────────

   // The shared dialog service with this window's XamlRoot set as host, refreshed
   // each call so it always anchors onto the live content.
   IDialogService& MainWindow::dialogs()
   {
      auto& service {ODialogService::getInstance()};
      service.setHost(Content().XamlRoot());
      return service;
   }

   // The About modal: a navy-panel-themed identity card (emblem, wordmark,
   // version) built lazily and reused. The view owns presentation; the two web
   // links it offers are injected so it stays decoupled from URLs and OpenWebLink.
   void MainWindow::ShowAbout()
   {
      if (!m_aboutDialog)
         m_aboutDialog = std::make_unique<ayzit::GUI::About::OAboutDialog>();

      m_aboutDialog->show(Content().XamlRoot(), {
         .onSourceCode = [this] { OpenWebLink(ayzit::Links::repository); },
         .onHomepage   = [this] { OpenWebLink(ayzit::Links::homepage); }});
   }

   // Build the conversion dialog, point it at the given models with this window as
   // its owner, keep it alive for its modal lifetime and show it.
   void MainWindow::OpenConversionWindowFor(std::vector<std::wstring> const& files)
   {
      // The dialog is modal over this window (it disables and centers on it). A
      // forwarded "Convert" can arrive while we are minimized, so restore first —
      // otherwise it centers on the off-screen rect and leaves the disabled owner
      // unreachable, freezing the app.
      RestoreIfMinimized();

      auto conversion {winrt::make_self<ConversionWindow>()};
      conversion->configure(files, getHWND());
      conversion->Closed({get_weak(), &MainWindow::OnConversionWindowClosed});

      m_conversion       = conversion;
      m_conversionWindow = conversion.as<Window>();
      m_conversionWindow.Activate();
   }

   void MainWindow::OnConversionWindowClosed(IInspectable const&, WindowEventArgs const&)
   {
      m_conversion       = nullptr;
      m_conversionWindow = nullptr;
   }

   // A later Ayzıt process forwarded its launch over the instance channel: convert
   // requests open (or extend) the conversion dialog; everything else is an "open"
   // — come to the front and show the model when one came along.
   void MainWindow::onInstanceMessage(std::wstring const& payload)
   {
      const ayzit::Launch::LaunchRequest request {ayzit::Launch::decodePayload(payload)};

      if (request.mode == ayzit::Launch::LaunchMode::Convert && !request.files.empty()) {
         RouteConvertRequest(request.files);
         return;
      }

      BringToFront();
      if (!request.files.empty())
         openModelFile(winrt::hstring {request.files.front()});
   }

   // An already-open dialog absorbs the new files; otherwise one opens for them.
   void MainWindow::RouteConvertRequest(std::vector<std::wstring> const& files)
   {
      if (m_conversion) {
         m_conversion->appendSources(files);
         return;
      }

      OpenConversionWindowFor(files);
   }

   // Pull the window back to the user: restore a minimized frame first, then take
   // the foreground — the forwarding process granted us the right before it sent.
   void MainWindow::BringToFront()
   {
      RestoreIfMinimized();
      SetForegroundWindow(getHWND());
   }

   // Un-minimize the frame so it is back on screen; a window in any other state is
   // left untouched. Restoring is synchronous, so a caller may then open an owned
   // modal centered on the real rect.
   void MainWindow::RestoreIfMinimized()
   {
      const bool overlapped {AppWindow().Presenter().Kind() == AppWindowPresenterKind::Overlapped};
      if (overlapped && GetPresenter().State() == OverlappedPresenterState::Minimized)
         GetPresenter().Restore();
   }

   void MainWindow::OpenWebLink(std::wstring const& url)
   {
      if (anka::System::Shell::OLinkOpener::getInstance().openWebLink(url))
         return;

      showLocalizedMessage(dialogs(), L"LinkFailTitle", L"LinkFailMessage", DialogSeverity::Error);
   }

   // ── Model picker ─────────────────────────────────────────────────────────────

   // Open a file picker filtered to the supported 3D formats, returning the chosen
   // path (empty on cancel). Coroutine: pickFile may resume on a background thread.
   IAsyncOperation<hstring> MainWindow::pickModelFile(HWND hwnd)
   {
      auto& picker {anka::Core::IO::OFilePicker::getInstance()};
      picker.setOwner(hwnd);

      const std::wstring initialDir {m_settings->getLastOpenDirectory()};
      hstring path {co_await picker.pickFile(ayzit::Formats::supportedModelExtensions(), initialDir)};
      co_return path;
   }

   // Decode off the UI thread (large imports plus texture decoding can take a
   // moment), then resume onto it to reflect the result.
   winrt::fire_and_forget MainWindow::LoadModel(hstring path)
   {
      auto lifetime {get_strong()};

      // Stamp this load before the background hop. Continuations resume in decode-
      // completion order, not issue order, so a stale generation is dropped on apply.
      const std::uint64_t generation {++m_loadGeneration};
      ShowLoadingScreen(path);

      co_await winrt::resume_background();
      Model model {readModelOffThread(std::wstring {path})};

      co_await wil::resume_foreground(DispatcherQueue());
      ApplyLoadedModel(std::move(model), path, generation);
   }

   void MainWindow::ApplyLoadedModel(Model model, hstring const& path, std::uint64_t generation)
   {
      if (generation != m_loadGeneration)
         return;   // a later open superseded this one; ignore the stale result

      if (model.empty()) {
         HideLoadingScreen();
         ReportLoadFailure(path);
         return;
      }

      m_model = std::move(model);
      AdoptModel(path);
      RememberOpenDirectory(path);

      if (!m_awaitingFirstFrame)
         HideLoadingScreen();   // no live renderer to wait for (e.g. the device was lost)
   }

   // Every open (picker, drop, shell launch) raises this through LoadModel. A newer open
   // just takes the screen over: it renames the file and forgets the older one's frame.
   void MainWindow::ShowLoadingScreen(hstring const& path)
   {
      m_awaitingFirstFrame = false;
      m_loadingShownAt     = std::chrono::steady_clock::now();

      LoadingFileName().Text(std::filesystem::path {std::wstring {path}}.filename().wstring());
      LoadingRing().IsActive(true);
      OpenTarget().Visibility(Visibility::Collapsed);
      LoadingOverlay().Visibility(Visibility::Visible);
   }

   // The empty-state prompt comes back only if there is still no model to show.
   void MainWindow::HideLoadingScreen()
   {
      m_awaitingFirstFrame = false;

      LoadingRing().IsActive(false);
      LoadingOverlay().Visibility(Visibility::Collapsed);
      OpenTarget().Visibility(m_model.empty() ? Visibility::Visible : Visibility::Collapsed);
   }

   // Polled each render tick: decoding is only half the wait, the GPU upload on the render
   // thread is the rest, so the screen lifts once the model is really visible.
   void MainWindow::HideLoadingScreenWhenPresented()
   {
      constexpr std::chrono::milliseconds k_minimumVisible {400};

      if (!m_awaitingFirstFrame || m_worker->modelPending())
         return;

      if (std::chrono::steady_clock::now() - m_loadingShownAt >= k_minimumVisible)
         HideLoadingScreen();
   }

   // Reflect a freshly decoded model across the UI: list its clips, enable or gray
   // the transport, start or park playback, hand its identity + stats to the HUD, and
   // upload it to the renderer.
   void MainWindow::AdoptModel(hstring const& path)
   {
      PopulateAnimations(m_model);
      ReflectAnimationAvailability(m_model.animated());
      StartOrParkPlayback();
      m_hud->setModelLoaded(true);
      RecordModelInfo(path);

      UploadModelToRenderer();   // last: the frame it triggers must already see the state above
   }

   // A rigged model starts moving on open; a static one parks the playhead so no
   // stale playback carries over from a prior model.
   void MainWindow::StartOrParkPlayback()
   {
      if (m_model.animated())
         m_transport->play();
      else
         m_transport->stop();
   }

   // Animation controls are live only when the model actually ships animation; a
   // static model (or no model) grays the whole transport cluster. IsEnabled blocks
   // interaction and dims the child controls; the opacity drop carries the same
   // "off" reading across the panel chrome (the Border, timeline and readout have no
   // disabled visual state of their own).
   void MainWindow::ReflectAnimationAvailability(bool hasAnimations)
   {
      TransportPanel().IsEnabled(hasAnimations);
      TransportPanel().Opacity(hasAnimations ? 1.0 : 0.5);
   }

   void MainWindow::OnModelDropped(const std::wstring& path)
   {
      LoadModel(hstring {path});
   }

   // Bind a file-drop target to the viewport, accepting exactly the formats the
   // reader can open, so a dropped model opens just like a picked one.
   void MainWindow::InitializeDropTarget()
   {
      m_dropTarget = std::make_unique<OFileDropTarget>();
      m_dropTarget->attach(ViewportRoot());
      m_dropTarget->allowExtensions(ayzit::Formats::supportedModelExtensions());
      m_dropTarget->onFileDropped([this](const std::wstring& path) { OnModelDropped(path); });
   }

   // Replace the seeded presets with the model's real clips (or a single
   // static-pose entry when the file ships no animation).
   void MainWindow::PopulateAnimations(const Model& model)
   {
      m_clips.clear();

      for (const auto& clip : model.animations)
         m_clips.push_back({clip.name, clip.duration, clip.ticksPerSecond, clip.durationTicks});

      if (m_clips.empty())
         m_clips.push_back({OLocalizationService::getInstance().text(L"AnimStaticPose"), std::chrono::milliseconds {0}});

      RefillAnimationCombo();
   }

   void MainWindow::RefillAnimationCombo()
   {
      AnimationCombo().Items().Clear();

      for (const auto& clip : m_clips)
         AnimationCombo().Items().Append(box_value(hstring {clip.name}));

      AnimationCombo().SelectedIndex(0);   // drives SelectAnimation through the handler
   }

   // Capture the loaded model's identity for the viewport HUD: its file name on the
   // first line and a per-attribute count block below, fed to the HUD's model-info
   // overlay (whose visibility the Options dialog governs).
   void MainWindow::RecordModelInfo(hstring const& path)
   {
      m_modelName = std::filesystem::path {std::wstring {path}}.filename().wstring();

      m_hud->setModelInfo(m_modelName, BuildModelStats(m_model));
   }

   // The localized count block: vertices, faces, materials, textures, animations —
   // one "Label: value" line each, in the current UI language.
   std::wstring MainWindow::BuildModelStats(const Model& model)
   {
      const OLocalizationService& loc {OLocalizationService::getInstance()};

      return loc.text(L"HudFieldVertices")   + L": " + ModelInfoText::vertices(model)  + L"\n"
           + loc.text(L"HudFieldFaces")      + L": " + ModelInfoText::triangles(model) + L"\n"
           + loc.text(L"HudFieldMaterials")  + L": " + ModelInfoText::materials(model) + L"\n"
           + loc.text(L"HudFieldTextures")   + L": " + ModelInfoText::textures(model)
           + BuildTextureBreakdown(model) + L"\n"
           + loc.text(L"HudFieldAnimations") + L": " + ModelInfoText::animations(model);
   }

   // The per-type texture sub-block under the "Textures: N" line: one indented, localized
   // "Label: count" line per PBR slot the model uses (base color, normal, metallic-
   // roughness, ...), so the user can confirm the normal + PBR maps were processed, not
   // just the base color. A slot the model omits is left out, keeping the block compact.
   std::wstring MainWindow::BuildTextureBreakdown(const Model& model)
   {
      const OLocalizationService& loc {OLocalizationService::getInstance()};
      std::wstring out;

      for (const auto& [slot, key] : k_textureSlotLabels)
         if (const std::size_t count = ModelInfoText::slotTextureCount(model, slot); count > 0)
            out += L"\n   " + loc.text(key) + L": " + std::to_wstring(count);

      return out;
   }

   // Record the folder this model came from (picker, drop, or shell launch) so
   // the next Open dialog starts there. Resolve to an absolute path first (a
   // command-line launch can pass a relative one, which would be meaningless next
   // run); skip anything that isn't a real absolute directory. Re-read before
   // writing so a concurrent settings write isn't clobbered.
   void MainWindow::RememberOpenDirectory(hstring const& path)
   {
      std::error_code ec;
      const std::filesystem::path full {std::filesystem::weakly_canonical(std::filesystem::path {std::wstring {path}}, ec)};
      const std::filesystem::path directory {full.parent_path()};
      if (ec || directory.empty() || !directory.is_absolute())
         return;

      m_settings->load();
      m_settings->setLastOpenDirectory(directory.wstring());
      m_settings->save();
   }

   void MainWindow::ReportLoadFailure(hstring const& path)
   {
      const OLocalizationService& loc {OLocalizationService::getInstance()};
      const std::wstring name {std::filesystem::path {std::wstring {path}}.filename().wstring()};
      const std::wstring message {std::vformat(loc.text(L"OpenModelFailMessage"), std::make_wformat_args(name))};

      dialogs().showMessage({loc.text(L"OpenModelFailTitle"), message, DialogSeverity::Error});
   }

   // The file dialog itself failed to open (no file was chosen yet) — distinct
   // from a chosen file that would not decode, which ReportLoadFailure covers.
   void MainWindow::ReportOpenError()
   {
      showLocalizedMessage(dialogs(), L"OpenPickerFailTitle", L"OpenPickerFailMessage", DialogSeverity::Error);
   }

   // A shell launch ("Open with" / "Convert with Ayzit" / double-click) routed in
   // from App: feed the path into the same load pipeline a picked file uses.
   void MainWindow::openModelFile(winrt::hstring const& path)
   {
      if (!path.empty())
         LoadModel(path);
   }

   // ── Window handle ────────────────────────────────────────────────────────────

   OverlappedPresenter MainWindow::GetPresenter()
   {
      return AppWindow().Presenter().as<OverlappedPresenter>();
   }

   HWND MainWindow::getHWND() const
   {
      HWND hwnd {nullptr};
      winrt::check_hresult(this->try_as<::IWindowNative>()->get_WindowHandle(&hwnd));

      return hwnd;
   }

   // ── Mouse cursor ───────────────────────────────────────────────────────────

   // Wrap the window content in one cursor host (the lone WinUI hook for a custom cursor),
   // then drive its shape with two rules consulted in order: a surface rule that feeds the
   // viewport's own hit-test (hand over the Direct2D caption / menu, move over the orbit
   // area) and so wins over its region, then a clickable rule that hands a hand to every
   // XAML control (the toolbar, the empty-state target, the panel handle). Anything else
   // falls through to the plain arrow.
   void MainWindow::InitializeCursors()
   {
      const winrt::Ayzit::OCursorHost host {WrapContentInCursorHost()};

      std::vector<std::unique_ptr<ICursorRule>> rules;
      rules.push_back(std::make_unique<OSurfaceCursorRule>(ViewportPanel(), [this] { return m_viewportCursor; }));
      rules.push_back(std::make_unique<OClickableCursorRule>());

      auto* sink {winrt::get_self<winrt::Ayzit::implementation::OCursorHost>(host)};
      m_cursorSink = sink;   // free-look hides / restores the cursor through this host
      m_cursorController = std::make_unique<OHoverCursorController>(
         host, std::move(rules), [sink](CursorShape shape) { sink->showCursor(shape); });
   }

   // Re-root the window's content under a fresh cursor host; the existing tree keeps its
   // place beneath it. Authored in code (not markup) so the XAML type generator never needs
   // the host's header.
   winrt::Ayzit::OCursorHost MainWindow::WrapContentInCursorHost()
   {
      const auto content {Content()};
      winrt::Ayzit::OCursorHost host {};

      Content(nullptr);
      host.Children().Append(content);
      Content(host);
      return host;
   }

   // ── 3D viewport ──────────────────────────────────────────────────────────────

   // Create the camera and subscribe to the panel's size / scale / pointer events.
   // The Direct3D 12 backend is brought up lazily on the first non-zero size, since
   // the panel reports 0×0 until it has been laid out.
   void MainWindow::InitializeViewport()
   {
      m_orbitCamera  = std::make_unique<OOrbitCamera>();
      m_freeCamera   = std::make_unique<OFlyCamera>();
      m_activeCamera = m_orbitCamera.get();   // the model opens in the orbit view
      m_hud = std::make_unique<OAyzitHudSource>();

      auto panel = ViewportPanel();
      panel.SizeChanged({this, &MainWindow::OnViewportSizeChanged});
      panel.CompositionScaleChanged({this, &MainWindow::OnViewportScaleChanged});
      HookViewportPointer(panel);
   }

   void MainWindow::HookViewportPointer(SwapChainPanel const& panel)
   {
      panel.PointerPressed({this, &MainWindow::OnViewportPointerPressed});
      panel.PointerMoved({this, &MainWindow::OnViewportPointerMoved});
      panel.PointerReleased({this, &MainWindow::OnViewportPointerReleased});
      panel.PointerCaptureLost({this, &MainWindow::OnViewportPointerCaptureLost});
      panel.PointerExited({this, &MainWindow::OnViewportPointerExited});
      panel.PointerWheelChanged({this, &MainWindow::OnViewportPointerWheel});
   }

   void MainWindow::OnViewportSizeChanged(IInspectable const&, SizeChangedEventArgs const&)
   {
      UpdateViewportSize();
   }

   void MainWindow::OnViewportScaleChanged(SwapChainPanel const&, IInspectable const&)
   {
      UpdateViewportSize();
   }

   // Logical DIPs scale up to physical back-buffer pixels by the panel's
   // composition scale, kept crisp at high DPI.
   std::uint32_t MainWindow::ScaledPixels(double dips, float scale)
   {
      return static_cast<std::uint32_t>(dips * scale + 0.5);
   }

   void MainWindow::UpdateViewportSize()
   {
      const float scaleX = ViewportPanel().CompositionScaleX();
      const float scaleY = ViewportPanel().CompositionScaleY();
      if (m_hud)
         m_hud->setDpiScale(scaleX);   // HUD lays out in DIPs over the pixel-sized target

      const std::uint32_t width  = ScaledPixels(ViewportPanel().ActualWidth(), scaleX);
      const std::uint32_t height = ScaledPixels(ViewportPanel().ActualHeight(), scaleY);
      if (width == 0 || height == 0)
         return;

      ResizeViewport(width, height, scaleX, scaleY);
   }

   void MainWindow::ResizeViewport(std::uint32_t width, std::uint32_t height, float scaleX, float scaleY)
   {
      if (!m_viewportReady) {
         if (O3DRenderer::getInstance().resize(width, height))   // brings the context up on the first call
            ActivateViewport(width, height);
      } else {
         ReconfigureViewport(width, height);
      }

      SetCamerasViewport(width, height);
      SetSwapChainScale(scaleX, scaleY);
   }

   // First successful bring-up: stand up the Direct2D compositor over the now-live D3D12
   // context, launch the render worker, bind the compositor's swap chain to the panel,
   // start the present loop, and apply any model opened before the surface existed.
   void MainWindow::ActivateViewport(std::uint32_t width, std::uint32_t height)
   {
      m_viewportReady = true;
      m_viewportWidth = width;
      m_viewportHeight = height;
      OD2DCompositor::getInstance().initialize(width, height);

      m_worker = std::make_unique<ORenderWorker>(O3DRenderer::getInstance(),
         OD3D12Context::getInstance(), OD2DCompositor::getInstance(), *m_hud);
      m_worker->setWindowActive(m_windowActive);
      OD2DCompositor::getInstance().setVsync(m_vsyncEnabled);   // present interval; the render thread paces

      BindSwapChain();      // associate the swap chain with the panel BEFORE the worker can present
      m_worker->start();
      StartRenderLoop();
      UploadModelToRenderer();
   }

   // A subsequent resize: pause the worker (it parks), then rebuild the depth, swap
   // chain and ring as the sole GPU owner, then resume. Generation-gated, so the
   // compositor drops any in-flight old-size frame.
   void MainWindow::ReconfigureViewport(std::uint32_t width, std::uint32_t height)
   {
      m_viewportWidth = width;
      m_viewportHeight = height;

      m_worker->beginReconfigure();
      O3DRenderer::getInstance().resize(width, height);
      OD2DCompositor::getInstance().resize(width, height);
      m_worker->endReconfigure();
   }

   // The camera-derived view snapshot pushed to the worker each tick (so the worker
   // never touches the UI-owned camera): combined view-projection + camera position.
   RenderView MainWindow::CurrentView()
   {
      RenderView view;
      DirectX::XMStoreFloat4x4(&view.viewProj,
         DirectX::XMMatrixMultiply(m_activeCamera->view(), m_activeCamera->projection()));

      const DirectX::XMFLOAT3 position = m_activeCamera->position();
      view.cameraPos      = {position.x, position.y, position.z, 1.0f};
      FillCameraSpot(view);   // the camera headlamp's per-frame axis + distance (sunDir is the fixed default)
      view.viewportWidth  = m_viewportWidth;
      view.viewportHeight = m_viewportHeight;

      ApplyViewportControlsToView(view);
      return view;
   }

   // Fold the viewport-controls selection into the per-frame snapshot: the grid + skybox
   // toggles, the shading + fill modes, and the ground plane the grid sits on (the
   // model's lowest point). All gated on a loaded model, so the empty viewport stays a
   // clean gray with nothing to draw under the HUD's empty-state fill.
   void MainWindow::ApplyViewportControlsToView(anka::Graphics::Renderer::RenderView& view) const
   {
      const bool hasModel = !m_model.empty();

      view.showGrid    = hasModel && m_vpControls.showGrid;
      view.showSkybox  = hasModel && m_vpControls.showSkybox;
      view.shadingMode = static_cast<std::uint32_t>(m_vpControls.shadingMode);
      view.fillMode    = static_cast<std::uint32_t>(m_vpControls.fillMode);
      view.groundY     = hasModel ? m_model.bounds.min.y : 0.0f;
      view.gridScale   = hasModel ? (std::max)(m_model.bounds.diagonal() * 0.5f, 0.001f) : 1.0f;
   }

   // The camera key light, a HEADLAMP: it points where the active camera looks (its
   // forward), so in free-fly it sweeps with your gaze. In orbit your gaze IS the model,
   // so it still lights the model exactly as the old aim-at-center key did (no change).
   // It is lifted up and to the left of the eye (SpotOffset) so it still casts a shadow
   // the viewer can see -- a light exactly at the eye shadows only the hidden far side.
   // The lighting, the perspective shadow frustum and the grid floor shadow all read
   // view.spotPos / view.cameraSpotDir. Skipped with no model -- the defaults stand.
   void MainWindow::FillCameraSpot(anka::Graphics::Renderer::RenderView& view) const
   {
      if (m_model.empty())
         return;

      const DirectX::XMFLOAT3 lookF  = m_activeCamera->forward();
      const DirectX::XMVECTOR look   = DirectX::XMLoadFloat3(&lookF);
      const DirectX::XMVECTOR eye    = DirectX::XMLoadFloat4(&view.cameraPos);
      const float            radius  = (std::max)(m_model.bounds.diagonal() * 0.5f, 0.001f);

      FillSpotTerms(view, DirectX::XMVectorAdd(eye, SpotOffset(look, radius)), SpotAimPoint(eye, look));
   }

   // The point the headlamp aims at: along the look ray, at the model's distance. In orbit
   // the look ray runs through the model center, so this resolves to the center (the spot
   // lights the model exactly as before); in free-fly it is wherever the gaze points, kept
   // at model range so the lit pool stays a sensible size.
   DirectX::XMVECTOR MainWindow::SpotAimPoint(DirectX::XMVECTOR eye, DirectX::XMVECTOR look) const
   {
      const DirectX::XMFLOAT3 centerF  = m_model.bounds.center();
      const DirectX::XMVECTOR toCenter = DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&centerF), eye);
      const float            dist      = (std::max)(DirectX::XMVectorGetX(DirectX::XMVector3Length(toCenter)), 0.001f);

      return DirectX::XMVectorAdd(eye, DirectX::XMVectorScale(look, dist));
   }

   // A camera-relative offset that lifts the spot up and to the left of the eye by a
   // fraction of the model radius, so it reads as an off-axis key light. Near a pole (a
   // straight up/down look) the world-up reference degenerates, so swing it to +Z there --
   // the same fix the camera's own up-vector uses.
   DirectX::XMVECTOR MainWindow::SpotOffset(DirectX::XMVECTOR forward, float radius) const
   {
      constexpr float k_up {0.85f};
      constexpr float k_left {0.55f};

      const DirectX::XMVECTOR ref = std::abs(DirectX::XMVectorGetY(forward)) > 0.99f
         ? DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f) : DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
      const DirectX::XMVECTOR right = DirectX::XMVector3Normalize(DirectX::XMVector3Cross(ref, forward));
      const DirectX::XMVECTOR up    = DirectX::XMVector3Cross(forward, right);

      return DirectX::XMVectorScale(
         DirectX::XMVectorSubtract(DirectX::XMVectorScale(up, k_up), DirectX::XMVectorScale(right, k_left)), radius);
   }

   // Store the spot's per-frame terms from its (offset) world position aimed at 'aimPoint':
   // the position itself, the aim axis, the reference distance the shading normalizes the
   // inverse-square against, and the cone's reach -- read alike by the lighting, the spot
   // shadow frustum and the grid floor shadow so they never disagree.
   void MainWindow::FillSpotTerms(anka::Graphics::Renderer::RenderView& view,
                                  DirectX::XMVECTOR spotPos, DirectX::XMVECTOR aimPoint) const
   {
      const DirectX::XMVECTOR toAim = DirectX::XMVectorSubtract(aimPoint, spotPos);
      const float refDist = (std::max)(DirectX::XMVectorGetX(DirectX::XMVector3Length(toAim)), 0.001f);

      DirectX::XMStoreFloat4(&view.spotPos, spotPos);
      view.spotPos.w = 1.0f;
      DirectX::XMStoreFloat4(&view.cameraSpotDir, DirectX::XMVector3Normalize(toAim));
      view.cameraSpotDir.w = 0.0f;
      view.cameraSpotRefDist = refDist;
      view.cameraSpotRange = refDist + (std::max)(m_model.bounds.diagonal(), 0.001f) * 2.0f;
   }

   void MainWindow::BindSwapChain()
   {
      IDXGISwapChain1* swapChain = OD2DCompositor::getInstance().swapChain();
      if (swapChain == nullptr)
         return;

      auto native = ViewportPanel().as<ISwapChainPanelNative>();
      winrt::check_hresult(native->SetSwapChain(swapChain));
   }

   // Map the pixel-sized swap chain back to the panel's logical size (the inverse of the
   // composition scale -- the standard SwapChainPanel DPI recipe). Routed through the
   // compositor so the call is serialized against the render thread's Present.
   void MainWindow::SetSwapChainScale(float scaleX, float scaleY)
   {
      OD2DCompositor::getInstance().setTransform(scaleX, scaleY);
   }

   void MainWindow::StartRenderLoop()
   {
      m_renderingToken = CompositionTarget::Rendering({this, &MainWindow::OnRendering});
   }

   void MainWindow::StopRenderLoop()
   {
      if (!m_renderingToken)
         return;

      CompositionTarget::Rendering(m_renderingToken);
      m_renderingToken = {};
   }

   // The UI-side per-frame pump (CompositionTarget::Rendering). It only PUSHES intent to the
   // render thread -- the latest camera + animation + HUD state -- which renders, composes and
   // presents on its own. Presenting was moved off this thread so the swap chain (not the UI
   // composition tick) paces the frame rate; this handler no longer touches the GPU.
   void MainWindow::OnRendering(IInspectable const&, IInspectable const&)
   {
      if (!m_viewportReady || !m_worker)
         return;

      if (m_worker->deviceRemoved() || OD2DCompositor::getInstance().deviceRemoved()) {
         HandleDeviceLoss();
         return;
      }

      UpdateFreeLook();   // fly the camera from this frame's keyboard + mouse, if active
      m_worker->submitView(CurrentView());
      m_worker->submitAnimation(CurrentPlaybackCue());

      PushHudState();
      HideLoadingScreenWhenPresented();
   }

   // Push the per-frame HUD inputs: the camera orientation (so the axis gizmo turns
   // with the view; only its rotation is read) and the window's maximized state (so
   // the caption shows the right restore/maximize glyph).
   void MainWindow::PushHudState()
   {
      DirectX::XMFLOAT4X4 view;
      DirectX::XMStoreFloat4x4(&view, m_activeCamera->view());

      m_hud->setViewOrientation(view);
      m_hud->setCaptionMaximized(GetPresenter().State() == OverlappedPresenterState::Maximized);
      m_hud->setViewportControlState(m_vpControls);
      m_hud->setRenderFps(m_worker->renderFps());   // the renderer's actual frame rate
   }

   // A lost GPU device (a TDR / driver reset, observed on the worker or the compositor):
   // stop the render loop and join the worker so the dead device is never touched again.
   // The last frame stays frozen on screen rather than the process crashing. Automatic
   // re-initialization is the next milestone; this is the safe floor beneath it.
   void MainWindow::HandleDeviceLoss()
   {
      StopFlying();   // a device loss mid-fly restores the cursor/orbit; capture is dropped by the
                      // pointer events — this runs from the render tick, which must never release it
      StopRenderLoop();
      if (m_worker)
         m_worker->stop();

      m_viewportReady = false;
      if (m_awaitingFirstFrame)
         HideLoadingScreen();   // that frame will never come
   }

   void MainWindow::UploadModelToRenderer()
   {
      if (!m_viewportReady || m_model.empty() || !m_worker)
         return;

      // Camera + clip go first, so even the model's very first frame is framed correctly.
      FrameCameraToModel();
      m_worker->submitView(CurrentView());
      m_worker->submitAnimation(CurrentPlaybackCue());
      m_worker->submitModel(std::make_shared<const Model>(m_model));   // the worker owns the D3D12 upload
      m_awaitingFirstFrame = true;
   }

   // Center the orbit camera on the model's world-space bounds and back off to fit, then
   // re-apply the saved view preset (so a model opens in the remembered axis/ortho view).
   void MainWindow::FrameCameraToModel()
   {
      const DirectX::XMFLOAT3 center = m_model.bounds.center();
      const float radius = (std::max)(m_model.bounds.diagonal() * 0.5f, 0.001f);

      m_orbitCamera->frame(center, radius);
      ApplyViewPreset(m_vpControls.viewPreset);
   }

   // ── Viewport pointer input (left-drag orbit, wheel dolly) ─────────────────────

   // A press first goes to the Direct2D overlays (the caption buttons, then the viewport-
   // controls menu); if neither consumes it, it starts an orbit (or is inert in the
   // title-bar strip beside the buttons).
   void MainWindow::OnViewportPointerPressed(IInspectable const&, PointerRoutedEventArgs const& args)
   {
      const auto point = args.GetCurrentPoint(ViewportPanel()).Position();

      if (TryBeginFreeLook(args))
         return;   // right-button hold flies the camera; it owns the pointer now

      if (PressOverlay(point, args))
         return;

      BeginOrbitOrTitle(point, args);
   }

   // Route a press to the caption buttons first, then the viewport-controls menu. Returns
   // true if an overlay claimed it (so no orbit starts behind it).
   bool MainWindow::PressOverlay(Point const& point, PointerRoutedEventArgs const& args)
   {
      const CaptionButton caption = CaptionAt(point);
      if (caption != CaptionButton::None) {
         BeginCaptionPress(caption, args);
         return true;
      }

      return BeginControlPress(ControlAt(point), args);
   }

   void MainWindow::BeginOrbitOrTitle(Point const& point, PointerRoutedEventArgs const& args)
   {
      constexpr float k_titleBandDip {40.0f};   // matches TitleBarDragArea height
      if (point.Y < k_titleBandDip)
         return;   // window chrome strip beside the buttons -- inert, not the model

      m_dragging = true;
      m_lastPointer = point;
      ViewportPanel().CapturePointer(args.Pointer());
   }

   void MainWindow::OnViewportPointerMoved(IInspectable const&, PointerRoutedEventArgs const& args)
   {
      if (m_freeLooking)
         return;   // the fly look is sampled per-frame from the OS mouse, not from moves

      if (StartFreeLookIfRightHeld(args))
         return;   // a right press arriving mid-orbit switches to the fly camera

      const auto point = args.GetCurrentPoint(ViewportPanel()).Position();
      if (m_pressedCaption != CaptionButton::None || m_controlPressing)
         return;   // an overlay press is in flight; its outcome is decided on release

      if (!m_dragging) {
         UpdateOverlayHover(point);
         return;
      }

      OrbitBy(point.X - m_lastPointer.X, point.Y - m_lastPointer.Y);
      m_lastPointer = point;
   }

   // Reflect the hovered overlay element back to the HUD: the caption button and the
   // viewport-controls header/item (with its localized name for the label strip).
   void MainWindow::UpdateOverlayHover(Point const& point)
   {
      const CaptionButton caption = CaptionAt(point);
      m_hud->setCaptionHover(caption);

      const VpHit hit = ControlAt(point);
      m_hud->setViewportControlHover(hit);
      m_hud->setViewportControlHoverLabel(hit.item != VpItem::None ? ControlLabel(hit.item) : std::wstring {});

      // Hand over a clickable overlay (caption button or menu header/item), a plain arrow
      // over an open dropdown's chrome, the 4-way move cursor over the bare orbit area. The
      // surface cursor rule reads this on each move.
      const bool clickable = caption != CaptionButton::None || hit.header != VpHeader::None || hit.item != VpItem::None;
      m_viewportCursor = clickable ? CursorShape::Hand : hit.insidePanel ? CursorShape::Default : CursorShape::Move;
   }

   void MainWindow::OnViewportPointerReleased(IInspectable const&, PointerRoutedEventArgs const& args)
   {
      if (m_freeLooking) {
         EndFreeLook();   // releasing the right button returns to the orbit view
         return;
      }

      if (m_pressedCaption != CaptionButton::None) {
         EndCaptionPress(args);
         return;
      }

      if (m_controlPressing) {
         EndControlPress(args);
         return;
      }

      m_dragging = false;
      ViewportPanel().ReleasePointerCapture(args.Pointer());
   }

   // A capture lost involuntarily (system gesture, deactivation) is a CANCEL, not a
   // release: drop any in-flight orbit, caption press or control press WITHOUT running
   // the command, so a stolen capture can never silently fire an overlay action.
   void MainWindow::OnViewportPointerCaptureLost(IInspectable const&, PointerRoutedEventArgs const&)
   {
      EndFreeLook();   // a stolen capture cancels free-look back to the orbit view

      m_dragging = false;
      m_pressedCaption = CaptionButton::None;
      m_hud->setCaptionPressed(CaptionButton::None);

      m_controlPressing = false;
      m_pressedControl = {};
      m_hud->setViewportControlPressed({});
   }

   void MainWindow::OnViewportPointerExited(IInspectable const&, PointerRoutedEventArgs const&)
   {
      m_hud->setCaptionHover(CaptionButton::None);
      m_hud->setViewportControlHover({});
      m_hud->setViewportControlHoverLabel(std::wstring {});
   }

   // Which caption button (if any) the DIP point hits — the HUD owns the layout, so
   // hit-testing and drawing agree. ActualWidth is in DIPs, matching the HUD's space.
   CaptionButton MainWindow::CaptionAt(Windows::Foundation::Point const& point)
   {
      return m_hud->captionAt(point.X, point.Y, static_cast<float>(ViewportPanel().ActualWidth()));
   }

   void MainWindow::BeginCaptionPress(CaptionButton button, PointerRoutedEventArgs const& args)
   {
      m_pressedCaption = button;
      m_hud->setCaptionPressed(button);
      ViewportPanel().CapturePointer(args.Pointer());
   }

   // A caption fires only if the release lands on the same button the press began on
   // (the standard click contract); a press dragged off and released simply cancels.
   void MainWindow::EndCaptionPress(PointerRoutedEventArgs const& args)
   {
      const CaptionButton hit = CaptionAt(args.GetCurrentPoint(ViewportPanel()).Position());
      const CaptionButton pressed = m_pressedCaption;

      m_pressedCaption = CaptionButton::None;
      m_hud->setCaptionPressed(CaptionButton::None);
      ViewportPanel().ReleasePointerCapture(args.Pointer());

      if (hit == pressed)
         ExecuteCaption(pressed);
   }

   // Wheel notches (±120 each): while free-looking they tune the fly speed, otherwise
   // they dolly the orbit camera multiplicatively — scroll up zooms in.
   void MainWindow::OnViewportPointerWheel(IInspectable const&, PointerRoutedEventArgs const& args)
   {
      const int delta = args.GetCurrentPoint(ViewportPanel()).Properties().MouseWheelDelta();

      if (m_freeLooking)
         AdjustFreeLookSpeed(delta);
      else
         m_orbitCamera->dolly(std::pow(1.1f, -static_cast<float>(delta) / 120.0f));
   }

   // Drag pixels -> radians: horizontal yaws, vertical pitches (inverted so a
   // downward drag tilts the model's top toward the viewer).
   void MainWindow::OrbitBy(float deltaX, float deltaY)
   {
      constexpr float sensitivity = 0.01f;

      LeaveAxisViewForOrbit();
      m_orbitCamera->orbit(deltaX * sensitivity, -deltaY * sensitivity);
   }

   // Both cameras share the viewport (aspect ratio), so a resize updates the pair —
   // whichever is active reads the right projection on the very next frame.
   void MainWindow::SetCamerasViewport(std::uint32_t width, std::uint32_t height)
   {
      m_orbitCamera->setViewport(width, height);
      m_freeCamera->setViewport(width, height);
   }

   // ── First-person free-look (right-button hold) ────────────────────────────────

   // A right-button press over a loaded model hands the view to the fly camera; any
   // other press (or no model) is left for the overlays / orbit to handle.
   bool MainWindow::TryBeginFreeLook(PointerRoutedEventArgs const& args)
   {
      if (m_freeLooking || m_model.empty() || !IsRightButtonPress(args))
         return false;

      EnterFreeLook(args);
      return true;
   }

   // WinUI raises only one PointerPressed per mouse, so a right press that arrives while
   // the left button is already orbiting comes through PointerMoved instead. Catch it so
   // the fly can be entered mid-orbit, dropping any in-flight orbit drag.
   bool MainWindow::StartFreeLookIfRightHeld(PointerRoutedEventArgs const& args)
   {
      if (!IsRightButtonPress(args) || !TryBeginFreeLook(args))
         return false;

      m_dragging = false;   // the fly took over from the in-progress orbit
      return true;
   }

   // A right-button fly can preempt an in-flight caption / menu press (left already down,
   // m_pressedCaption set, pointer captured). CANCEL that press here so it can't decide a
   // command on the eventual left release -- otherwise flying then releasing over the same
   // button could silently fire Minimize / Maximize / Close. Mirrors the capture-lost cancel.
   void MainWindow::CancelOverlayGesture()
   {
      m_pressedCaption = CaptionButton::None;
      m_hud->setCaptionPressed(CaptionButton::None);

      m_controlPressing = false;
      m_pressedControl = {};
      m_hud->setViewportControlPressed({});
   }

   // Hand the view to the fly camera, seeded where the orbit camera was, and grab the
   // mouse: capture the pointer, hide + center the cursor, and reset the frame clock so
   // the first fly step takes a zero dt (no lurch from the press-to-first-frame gap).
   void MainWindow::EnterFreeLook(PointerRoutedEventArgs const& args)
   {
      CancelOverlayGesture();   // drop any caption / menu press the fly preempts
      SeedFreeCameraFromActive();
      m_freeLooking   = true;
      m_activeCamera  = m_freeCamera.get();
      m_haveFrameTime = false;

      m_freeLook.begin(getHWND());
      m_cursorSink->hideCursor();
      ViewportPanel().CapturePointer(args.Pointer());
   }

   // Leave the fly camera: end the Win32 mouse session, restore the cursor and point the
   // view back at the untouched orbit camera — but DELIBERATELY leave the pointer capture
   // alone. The capture's lifetime belongs to the pointer events (it is dropped when the
   // mouse finally goes up), never to this render-tick stop, so it is never released while
   // a button is still in contact. Safe to call when not free-looking.
   void MainWindow::StopFlying()
   {
      if (!m_freeLooking)
         return;

      m_freeLooking  = false;
      m_activeCamera = m_orbitCamera.get();

      m_freeLook.end();
      m_cursorSink->showCursor(m_viewportCursor);
   }

   // Leave free-look AND drop the mouse grab. Used only from the genuine pointer events (a
   // real release, an involuntary capture loss) and the external cancels (focus / device
   // loss) — every context where releasing the capture is legal. Safe to call when not
   // free-looking; the guard ensures the capture is dropped only for a session we owned.
   void MainWindow::EndFreeLook()
   {
      if (!m_freeLooking)
         return;

      StopFlying();
      ViewportPanel().ReleasePointerCaptures();
   }

   // A free-look starts only on a mouse right-button press; touch / pen have no right
   // button, so they never fly and keep their normal orbit / tap behavior.
   bool MainWindow::IsRightButtonPress(PointerRoutedEventArgs const& args)
   {
      if (args.Pointer().PointerDeviceType() != winrt::Microsoft::UI::Input::PointerDeviceType::Mouse)
         return false;

      return args.GetCurrentPoint(ViewportPanel()).Properties().IsRightButtonPressed();
   }

   // Seat the fly camera exactly where the orbit camera is looking from, so taking over
   // the view is seamless; the model's bounding radius sizes its depth range and its
   // center bounds how far the fly may roam (see OFlyCamera::clampToFocus).
   void MainWindow::SeedFreeCameraFromActive()
   {
      const float radius = (std::max)(m_model.bounds.diagonal() * 0.5f, 0.001f);

      m_freeCamera->place(m_orbitCamera->position(), m_orbitCamera->forward(), radius, m_model.bounds.center());
   }

   // Per render tick while free-looking: sample the keyboard + mouse and fly the camera
   // by the elapsed frame time, so motion stays smooth and frame-rate independent. The
   // physical right button is the authoritative end condition (WinUI's PointerReleased
   // does not fire while another mouse button is still held), so a release ends the fly.
   void MainWindow::UpdateFreeLook()
   {
      if (!m_freeLooking)
         return;

      const FreeLookSample sample = m_freeLook.poll();
      if (!sample.rightHeld) {
         StopFlying();   // back to orbit; the pointer events drop the grab once the mouse is up
         return;
      }

      ApplyFreeLook(sample, FrameDeltaSeconds());
   }

   // Turn the raw sample into camera motion: mouse pixels → radians of look (Y inverted
   // so pushing the mouse up looks up), and the move axes → a world-space step scaled by
   // the model-relative fly speed and the frame time.
   void MainWindow::ApplyFreeLook(FreeLookSample const& sample, float dt)
   {
      constexpr float k_lookSensitivity = 0.0022f;   // radians per mouse pixel

      m_freeCamera->look(sample.lookX * k_lookSensitivity, -sample.lookY * k_lookSensitivity);

      const float step = FreeLookSpeed(sample.boost) * dt;
      m_freeCamera->moveBy(sample.forward * step, sample.strafe * step, sample.lift * step);
   }

   // The fly speed in world units per second, scaled to the model so it feels the same
   // for a teacup or a cathedral; Shift boosts it ×4. m_freeLookSpeedScale (wheel-tuned)
   // is the user's multiplier on top.
   float MainWindow::FreeLookSpeed(bool boost) const
   {
      const float base = (std::max)(m_model.bounds.diagonal(), 0.001f) * m_freeLookSpeedScale;

      return boost ? base * 4.0f : base;
   }

   // The wheel tunes the fly speed while free-looking (each notch ~10%), clamped to a
   // sane window so it never crawls to a halt or rockets off.
   void MainWindow::AdjustFreeLookSpeed(int wheelDelta)
   {
      const float factor = std::pow(1.1f, static_cast<float>(wheelDelta) / 120.0f);

      m_freeLookSpeedScale = std::clamp(m_freeLookSpeedScale * factor, 0.05f, 20.0f);
   }

   // Seconds since the previous call, via the steady clock; the first call after a fresh
   // session seeds the clock and returns zero, and a long stall (a breakpoint, a title-
   // bar drag) is capped so the fly never lurches across the gap.
   float MainWindow::FrameDeltaSeconds()
   {
      const auto now = std::chrono::steady_clock::now();
      if (!m_haveFrameTime) { m_lastFrameTime = now; m_haveFrameTime = true; return 0.0f; }

      const float dt = std::chrono::duration<float>(now - m_lastFrameTime).count();
      m_lastFrameTime = now;
      return (std::min)(dt, 0.1f);
   }

   // ── Viewport controls (Direct2D Scene / View / Render menu) ───────────────────

   anka::Graphics::Overlay::VpHit MainWindow::ControlAt(Point const& point)
   {
      return m_hud->viewportControlAt(point.X, point.Y, static_cast<float>(ViewportPanel().ActualWidth()));
   }

   // A press on a header or item starts a control press (resolved on release); a press
   // inside the open dropdown but not on an item is swallowed; a press off the menu
   // closes any open dropdown. Returns true when the menu consumed the press.
   bool MainWindow::BeginControlPress(VpHit const& hit, PointerRoutedEventArgs const& args)
   {
      const bool onMenu = hit.header != VpHeader::None || hit.item != VpItem::None || hit.insidePanel;
      if (!onMenu)
         return DismissOpenDropdown();

      m_controlPressing = true;
      m_pressedControl = hit;
      m_hud->setViewportControlPressed(hit);
      ViewportPanel().CapturePointer(args.Pointer());
      return true;
   }

   // A click off the menu closes an open dropdown (and consumes the click); with nothing
   // open it consumes nothing, so the press falls through to an orbit.
   bool MainWindow::DismissOpenDropdown()
   {
      if (m_hud->viewportOpenHeader() == VpHeader::None)
         return false;

      CloseControlDropdown();
      return true;
   }

   // A control fires only if the release lands on the same element the press began on
   // (the standard click contract); a press dragged off and released simply cancels.
   void MainWindow::EndControlPress(PointerRoutedEventArgs const& args)
   {
      const VpHit hit = ControlAt(args.GetCurrentPoint(ViewportPanel()).Position());
      const VpHit pressed = m_pressedControl;

      m_controlPressing = false;
      m_pressedControl = {};
      m_hud->setViewportControlPressed({});
      ViewportPanel().ReleasePointerCapture(args.Pointer());

      ResolveControlClick(hit, pressed);
   }

   void MainWindow::ResolveControlClick(VpHit const& hit, VpHit const& pressed)
   {
      if (pressed.header != VpHeader::None && hit.header == pressed.header)
         ToggleControlDropdown(pressed.header);
      else if (pressed.item != VpItem::None && hit.item == pressed.item)
         ApplyControlCommand(pressed.item);
   }

   void MainWindow::ToggleControlDropdown(VpHeader header)
   {
      const VpHeader open = m_hud->viewportOpenHeader();
      m_hud->setViewportOpenHeader(open == header ? VpHeader::None : header);
   }

   void MainWindow::CloseControlDropdown()
   {
      m_hud->setViewportOpenHeader(VpHeader::None);
   }

   // Apply a clicked item: update the selection, persist it, and reflect it onto the HUD.
   void MainWindow::ApplyControlCommand(VpItem item)
   {
      MutateControlState(item);
      PersistViewportControls();
      m_hud->setViewportControlState(m_vpControls);
   }

   // Toggles flip; the View / shading / fill items are radio selections (set the index).
   void MainWindow::MutateControlState(VpItem item)
   {
      if (item == VpItem::ShowGrid)        m_vpControls.showGrid = !m_vpControls.showGrid;
      else if (item == VpItem::ShowSkybox) m_vpControls.showSkybox = !m_vpControls.showSkybox;
      else if (isViewItem(item))           SelectViewPreset(vpIndex(item) - vpIndex(VpItem::ViewPerspective));
      else if (isShadingItem(item))        m_vpControls.shadingMode = vpIndex(item) - vpIndex(VpItem::ShadeLit);
      else                                 m_vpControls.fillMode = vpIndex(item) - vpIndex(VpItem::FillSolid);
   }

   void MainWindow::SelectViewPreset(int preset)
   {
      m_vpControls.viewPreset = preset;
      ApplyViewPreset(preset);
   }

   void MainWindow::ApplyViewPreset(int preset)
   {
      m_orbitCamera->setStandardView(viewPresetFor(preset));
   }

   // Dragging to orbit leaves any axis/ortho preset for free perspective; reflect that in
   // the menu + settings (the camera itself drops ortho inside orbit()).
   void MainWindow::LeaveAxisViewForOrbit()
   {
      if (m_vpControls.viewPreset == 0)
         return;

      m_vpControls.viewPreset = 0;
      m_settings->load();   // re-read so a concurrent settings write (e.g. an open Convert window) isn't clobbered
      m_settings->setViewPreset(0);
      m_settings->save();
   }

   void MainWindow::LoadViewportControls()
   {
      m_vpControls.showGrid    = m_settings->isShowGridEnabled();
      m_vpControls.showSkybox  = m_settings->isShowSkyboxEnabled();
      m_vpControls.viewPreset  = m_settings->getViewPreset();
      m_vpControls.shadingMode = m_settings->getShadingMode();
      m_vpControls.fillMode    = m_settings->getFillMode();

      m_hud->setViewportControlState(m_vpControls);
   }

   void MainWindow::PersistViewportControls()
   {
      m_settings->load();   // re-read so a concurrent settings write (e.g. an open Convert window) isn't clobbered
      m_settings->setShowGridEnabled(m_vpControls.showGrid);
      m_settings->setShowSkyboxEnabled(m_vpControls.showSkybox);
      m_settings->setViewPreset(m_vpControls.viewPreset);
      m_settings->setShadingMode(m_vpControls.shadingMode);
      m_settings->setFillMode(m_vpControls.fillMode);
      m_settings->save();
   }

   std::wstring MainWindow::ControlLabel(VpItem item) const
   {
      return OLocalizationService::getInstance().text(controlLabelKey(item));
   }
}
