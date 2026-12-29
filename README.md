<div align="center">

<img src="Assets/Square150x150Logo.scale-200.png" width="120" alt="Ayzıt logo" />

# Ayzıt

**A fast, free 3D model viewer & converter for Windows.**

Open 40+ model formats — FBX, glTF, OBJ, COLLADA, STL, and more — inspect them under a
physically based real-time renderer, scrub their skeletal animations, and convert between
formats straight from the Explorer right-click menu.

[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)](https://en.cppreference.com/w/cpp/20)
[![WinUI 3](https://img.shields.io/badge/UI-WinUI%203%20(C%2B%2B%2FWinRT)-0078D6?logo=windows&logoColor=white)](https://learn.microsoft.com/windows/apps/winui/winui3/)
[![Direct3D 12](https://img.shields.io/badge/render-Direct3D%2012%20%2B%20HLSL-107C10?logo=microsoft&logoColor=white)](https://learn.microsoft.com/windows/win32/direct3d12/directx-12-programming-guide)
[![Platform](https://img.shields.io/badge/platform-Windows%2010%20%2F%2011%20x64-0078D6?logo=windows11&logoColor=white)](#requirements)
[![License: MIT](https://img.shields.io/badge/license-MIT-green.svg)](LICENSE)

</div>

---

## Table of contents

- [About](#about)
- [Features](#features)
- [Supported formats](#supported-formats)
- [Architecture & design](#architecture--design)
- [Tech stack](#tech-stack)
- [Project layout](#project-layout)
- [Building from source](#building-from-source)
- [Tests](#tests)
- [Installation](#installation)
- [Localization](#localization)
- [Roadmap](#roadmap)
- [License](#license)

---

## About

**Ayzıt** is a native Windows desktop application for viewing and converting 3D models.
Like its sibling project **Talay**, it is built from the ground up in **modern C++20**,
with **WinUI 3 / C++‑WinRT** for the interface and the **Win32 API** for everything
underneath it (shell integration, single‑instance coordination, input, persistence). The
viewport is driven by a hand‑written **Direct3D 12** renderer — a deferred, **physically
based** pipeline — composited to the window through a **Direct2D / Direct3D 11‑on‑12**
bridge, and models are imported and exported with **Assimp** (textures decoded through
**WIC** / **FreeImage**).

The codebase (~40k lines) is deliberately split into two layers:

- **`framework/`** — an application‑agnostic C++ framework (`anka::*`) of reusable
  building blocks: the Direct3D 12 device and render‑pass chain, the threaded compositor,
  model decoding, animation, cameras, dialogs, menus, transport, settings, shell, and
  single‑instance channels. Nothing in here knows what Ayzıt is — it is shared, unchanged,
  with the Talay project.
- **the main folder** — the Ayzıt application itself (`ayzit::*`): the viewer window, the
  conversion window, the settings flow, the shell footprint, the HUD, and the WinUI views
  that wire the framework pieces together.

This is a portfolio project: the goal is not just a working program, but a clean,
well‑documented, **SOLID** codebase that demonstrates design‑pattern fluency and idiomatic
modern C++. The rendering follows the techniques from **learnopengl.com** and
**Real‑Time Rendering (4th ed.)** — the HLSL shaders even cite the chapters they implement.

---

## Features

### Viewing & rendering
- **Physically based deferred renderer** (Direct3D 12) — geometry is rasterized into a
  **G‑buffer**, then lit in a full‑screen pass with **Cook‑Torrance PBR**
  (GGX / Trowbridge‑Reitz distribution, Smith geometry, Schlick Fresnel).
- **Image‑based lighting** — diffuse ambient is convolved into an irradiance map from the
  skybox cubemap, with a Fresnel‑weighted environment reflection for the indirect specular.
- **Two analytic lights** — a world‑fixed warm **sun** key (directional) plus a neutral
  **fill spot** pinned to the camera (a headlight), tuned to scientific colour temperatures.
- **Two real‑time shadow casters** — an orthographic shadow map for the sun and a
  perspective shadow map for the spot, both **PCF**‑filtered and re‑rendered every frame.
- **Post‑processing** — **SSAO**, **bloom**, **ACES filmic** tone mapping with exposure,
  **FXAA**, and an sRGB resolve.
- **Scene helpers** — an infinite, shadow‑catching **ground grid** and a cubemap **skybox**,
  both toggleable.
- **Render modes** — **Lit / Unlit / Lighting‑only** shading crossed with
  **Solid / Wireframe / Point** fill, selectable live from the viewport menu.
- **Standard views** — Perspective plus orthographic **Top / Bottom / Left / Right / Back**
  presets.
- **Direct2D overlays** — everything painted *on* the viewport (the top‑centre
  **Scene / View / Render** dropdown menu, the orientation gizmo, the window
  min/max/close buttons, the HUD) is drawn with **Direct2D**, never XAML, so it lives in the
  same surface as the 3D.

### Animation
- **Skeletal animation** via **linear‑blend skinning** — bone palettes are built each frame
  on the GPU timeline; a model with no rig holds its **bind pose**.
- A **UE5‑style transport**: play / pause, speed (0.25× – 2.0×), previous / next clip,
  ±2× **shuttle** (hold to jog), and a **frame‑accurate, scrubbable timeline** whose ruler
  counts the clip's own frames.
- Clips play at the **file's own speed** (including each format's default rate when a file
  states none) and at **60 fps or the display's refresh rate**, whichever is higher: the render
  thread poses every frame for its own instant instead of waiting for the UI thread.
- Rigged models **auto‑play** on open; static ones park the playhead so no stale playback
  carries over.

### Cameras & navigation
- An **orbit (turntable) camera** with cursor‑anchored wheel **zoom / dolly**.
- A **free‑fly FPS mode** — hold the right mouse button for **WASD + Q/E + Shift** movement
  with mouse‑look; release to snap back to the exact orbit view you left.
- Orthographic and perspective projections share one camera interface, swapped without
  losing your place.

### Conversion
- Convert the loaded model to **any Assimp‑writable format** (FBX, glTF / GLB, OBJ,
  COLLADA, STL, PLY, 3DS, X, …), with **texture embedding**, off the UI thread.
- The embed switch follows the target format: always on for **GLB**, free to choose for **FBX**
  and **glTF**, off for formats that can only reference image files.
- **"Convert with Ayzıt"** Explorer context‑menu verb — right‑click a model and convert
  without opening the viewer.
- A dedicated, themed **conversion window** that can absorb further files forwarded from
  later launches.

### System & shell integration
- **Single‑instance** application: the first process serves all UI; later launches
  (double‑clicked exe, file‑open, per‑file convert) forward their request over a named
  channel and exit. A restart relaunches itself with `--relaunch` and **reclaims** the
  channel rather than forwarding to the dying predecessor.
- **File‑type associations** ("Open with") and the convert verb are registered per‑user
  (HKCU), **default‑on** on first run (no installer needed) and **self‑healing** — every
  launch re‑points the verbs at the current executable.
- A **threaded present path** with a frame‑latency **waitable swap chain**: with vsync on
  the render thread paces to the refresh; with it off the engine free‑runs while the
  display still shows one frame per refresh.
- A **custom‑chrome window** (no system title bar — the min/max/close buttons are drawn in
  Direct2D over the viewport), a **collapsible** control panel, and a real taskbar / Alt‑Tab
  icon pushed onto the WinUI window.
- A toggleable **HUD**: a QPC‑timed FPS readout and a model‑info block (file name, plus
  vertex / triangle / material / per‑slot texture / animation counts).
- **Always‑on‑top** toggle, and remembered window bounds, last‑open folder, and conversion
  output folder.

### Polish
- **Bilingual UI** — English and Turkish, auto‑selected from the OS display language and
  overridable in Options (the choice survives a restart).
- A navy **"Gece Mavisi"** theme across the Options / About / Conversion dialogs, with
  rose‑gold **"Gül Tanrıçası"** accents.
- Ships **self‑contained** and **unpackaged** — it runs on a clean machine with no runtime
  prerequisites.

---

## Supported formats

Import is powered by **Assimp**, covering **40+ formats**. The viewer, drag‑drop target,
converter, and shell registration all read from a **single source of truth**
([`ModelFormats.hpp`](ModelFormats.hpp)) derived from Assimp's own importer list (minus a
small deny‑list of generic extensions such as `.xml` / `.raw` that a viewer must not seize):

```
Common     FBX · glTF 2.0 / GLB · OBJ · COLLADA (DAE) · STL · PLY · 3DS · BLEND · X (DirectX)
Extended   LWO / LWS · MD2 / MD3 / MD5 · MDL · AC · ASE · DXF · IFC · OFF · OGEX · B3D · Q3D · …
```

Export (conversion) uses **Assimp's exporters** — FBX, glTF 2.0 / GLB, OBJ, COLLADA, STL,
PLY, 3DS, X, 3MF, and more — defaulting to **FBX**, with an option to **embed textures**
into the output where the format allows it.

> Textures referenced by a model (embedded or external) are decoded through **WIC**, with
> **FreeImage** as a fallback. Ayzıt shows only the maps a model actually references — it
> does not guess loose files by name.

---

## Architecture & design

Ayzıt is structured around a strict **framework ↔ application** boundary and a small,
consistent set of conventions — the same ones used in Talay.

### Conventions
- **`I`‑prefixed interfaces, `O`‑prefixed implementations** — every collaborator is
  programmed against an abstract interface; concrete `O…` classes are the only place a
  policy is decided.
- **Namespaces mirror folders** — `anka::Graphics::Renderer`, `anka::Graphics::Compositor`,
  `anka::Graphics::Model`, `anka::System::Shell`, `ayzit::Settings`, `ayzit::Shell`, …
- **Pimpl everywhere** — public headers expose intent, not includes; heavy dependencies
  (Direct3D 12, Assimp, `<thread>`) stay in the `.cpp`. This keeps the framework's
  compile‑time surface small and its ABI stable.
- **Short functions** — functions are kept to roughly ten lines, each doing one thing.

### Design principles & patterns

The code is written against *Clean Code*, the *Effective C++ / STL* series, *C++ Coding
Standards*, and *Modern C++ Design*, applying **SOLID** throughout. Patterns in active use
include:

| Pattern | Where |
| --- | --- |
| **Strategy** | `IModelDecoder` / `IModelExporter` (Assimp), `IRenderPass` (each pass), `ICamera` → `IOrbitCamera` / `IFlyCamera`, `ICursorRule`, `IFramingPolicy` |
| **Chain / Pipeline** | `ORenderPassChain` — an ordered list of `IRenderPass` (G‑buffer → SSAO → lighting → skybox → grid → bloom → tone‑map) |
| **Producer / Consumer (mailbox)** | `OSharedFrameRing` + `OFrameMailbox` — the render worker produces frames, the present step consumes the newest, with fence‑gated back‑pressure |
| **Facade** | `IShellIntegration` (the whole Windows shell footprint behind `install` / `uninstall` / `applyFileTypes` / `applyConvertVerb`), `IModelConverter`, `ICompositor` |
| **Model‑View‑Presenter** | `OSettingsPresenter` keeps the WinUI settings dialog thin; the conversion / about views own only presentation |
| **Factory / Builder** | bitmap & surface‑bitmap factories, `OPsoBuilder`, `ORootSigBuilder`, `OFrameDescriptorRing` |
| **Observer** | transport position / status callbacks, the instance‑channel message pump, drag‑drop callbacks |
| **Singleton (Meyers)** | `OD3D12Context`, `O3DRenderer`, `OD2DCompositor`, `OModelFileReader`, localization, dialog service, shell registrar |
| **Dependency Injection** | constructor‑injected interfaces and `std::function` callbacks; composition happens in `App.xaml.cpp` |

### Composition root

`App.xaml.cpp`'s `OnLaunched` is the single place where the launch is routed and the
concrete pieces are assembled:

```mermaid
flowchart TD
    A[OnLaunched] --> B{Launch mode?}
    B -->|--register / --unregister-shell| C[OShellIntegration -> HKCU, then Exit]
    B -->|normal / open / convert / relaunch| D{Claim single-instance channel?}
    D -->|already owned| E{Relaunch?}
    E -->|yes| F[Wait for channel, reclaim it]
    E -->|no| G[Forward request to owner, then Exit]
    D -->|claimed| H{Convert mode?}
    H -->|yes| I[ConversionWindow]
    H -->|no| J[MainWindow -> viewport / transport / HUD]
```

### Rendering pipeline

```
Assimp ─▶ OModelFileReader ─▶ Model (meshes · materials · textures · skeleton · clips · AABB)
                                   │  uploaded once to the GPU (VB / IB · SRV heap · bone palette)
                                   ▼
   ┌──────────────── render worker thread, once per frame ────────────────┐
   │  updateAnimation (linear-blend skinning)                             │
   │     ▶ G-Buffer  ▶ SSAO  ▶ Lighting (IBL + sun + spot, 2× PCF shadow) │
   │     ▶ Skybox    ▶ Grid  ▶ Bloom  ▶ Tone-map (ACES) + FXAA            │
   │     ▶ Direct2D composite (HUD · menu · gizmo · caption buttons)      │
   │     ▶ Present   (frame-latency waitable; vsync paces here)           │
   └──────────────────────────────────────────────────────────────────────┘
              ▲ camera · clip · time snapshots pushed from the UI thread
```

### Threading model

The UI thread never touches the GPU during a frame. Each `CompositionTarget.Rendering`
tick it only **snapshots** the camera, the active clip, and the playhead and hands them to
the render worker. A dedicated **worker thread** owns the whole frame — render the 3D scene,
composite the Direct2D HUD on top, and present — so a 60 Hz vsync can never throttle input
or animation. A **shared frame ring** plus a latest‑wins **mailbox** decouple produce from
present, and a frame‑latency **waitable** swap chain paces (vsync on) or polls (vsync off)
the display without blocking the producer. Resizes pause the worker, rebuild the swap chain
and depth as the sole GPU owner, then resume, with a generation counter dropping any
in‑flight old‑size frame.

---

## Tech stack

| Area | Technology |
| --- | --- |
| Language | **C++20** (MSVC v145 / VS 2026 toolset; falls back to v143 / C++17 on VS 2022) |
| UI | **WinUI 3** via **C++/WinRT**, XAML, themed styles |
| Rendering | **Direct3D 12** + **HLSL** (Shader Model 5.1), deferred PBR pipeline |
| Compositing | **Direct2D** / **DirectWrite** over a **Direct3D 11‑on‑12** bridge, swap‑chain panel |
| Model I/O | **Assimp** — 40+ import formats, Assimp exporters for conversion |
| Image decoding | **WIC** (+ **FreeImage**) for embedded / external textures |
| Platform | **Win32 API** — shell registration, single‑instance mutex / named channel, raw input, known folders, window icon, high‑resolution timing |
| Build | MSBuild + NuGet (Windows App SDK, **self‑contained**, x64‑only) |

---

## Project layout

```
Ayzit/
├─ framework/                 # anka:: — reusable, application-agnostic C++ framework
│  ├─ Core/                   #   Object, IO (files / ini / picker / folders),
│  │                          #   Localization, RecentFiles, Settings, Error handling
│  ├─ Graphics/               #   D3D12 (device, PSO / root-sig / descriptor builders),
│  │  ├─ Renderer/            #   the deferred renderer: pass chain, RenderView, IBL baker
│  │  │  ├─ Passes/           #     G-buffer · SSAO · lighting · skybox · grid · bloom · tone-map
│  │  │  └─ Shaders/          #     HLSL (PBR, shadows, post) compiled to embedded headers
│  │  ├─ Compositor/          #   render worker, frame ring + mailbox, 11-on-12 bridge, D2D
│  │  ├─ Model/               #   Assimp decode + Model DTOs (mesh / material / skeleton / clips)
│  │  ├─ Animation/           #   skeleton, pose, keyframe sampler (skinning)
│  │  ├─ Camera/              #   orbit + free-fly cameras
│  │  ├─ ModelConversion/     #   Assimp export façade + exporter strategy
│  │  ├─ Overlay/             #   Direct2D viewport menu, axis gizmo, caption buttons
│  │  └─ Image / Bitmap / …   #   texture decode, surface bitmaps, printing
│  ├─ GUI/                    #   Transport, Dialog, DragDrop, Cursor, Menu, Viewport
│  └─ System/                 #   Shell, Instance, Input (free-look), Process, Time, Window
│
├─ *.hpp / *.cpp              # ayzit:: — the application (flat in the main folder,
│                             #   grouped by filters in the .vcxproj)
│   ├─ App.xaml.*             #   composition root & launch routing
│   ├─ MainWindow.xaml.*      #   viewport host, input, transport, model load, HUD
│   ├─ ConversionWindow.xaml.*#   single & batch conversion
│   ├─ OAyzitSettings / …     #   settings store + MVP presenter + themed dialog
│   ├─ OShellIntegration.*    #   Ayzıt's Windows shell footprint
│   └─ ModelFormats.*         #   the supported-format single source of truth
│
├─ Strings/                   # en-US & tr-TR .resw resources
├─ Styles/                    # XAML theme / control styles
├─ Assets/                    # icons, tiles, and the skybox cubemap
├─ libs/                      # Assimp + FreeImage (headers + import libs + runtime DLLs)
├─ tests/                     # GoogleTest suite (AyzitTests): unit/ mirrors the source folders,
│                             #   support/ holds the fakes, builders and the XAML / Win32 seams
├─ tools/                     # sign-ayzit.ps1 (Authenticode code signing)
├─ Ayzit.iss                  # Inno Setup installer script (-> installer\Ayzit-Setup-*.exe)
└─ Ayzit.slnx / Ayzit.vcxproj # solution & project (with filters)
```

> The application files are kept flat in the main folder and organized through
> **project filters** in the `.vcxproj`, while the reusable `framework/` lives in real
> subfolders so it can be lifted into other programs unchanged.

---

## Building from source

### Requirements

- **Windows 10 / 11 (x64)** — the app is **x64‑only** (the Assimp and FreeImage import libs
  are x64; other platforms fail at link).
- **Visual Studio 2026** (or Build Tools) with:
  - *Desktop development with C++*
  - the **v145** platform toolset and a recent Windows 10 / 11 SDK
  - VS 2022 (v143) also builds, at C++17
- The C++/WinRT and Windows App SDK NuGet packages (restored automatically).
- A GPU with **Direct3D 12** support (the device falls back to **WARP** if none is present).

### Build (Debug)

From a *Developer PowerShell*:

```powershell
& "C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe" `
    .\Ayzit.slnx /t:Restore,Build /p:RestorePackagesConfig=true /p:Configuration=Debug /p:Platform=x64 /v:minimal
```

Use `/t:Build` (dropping `Restore`) for incremental rebuilds once packages are restored.
You can also just open `Ayzit.slnx` in Visual Studio and press **F5**. The build stages the
Windows App SDK runtime DLLs, `assimp-vc145-mt.dll`, and `FreeImage.dll` next to the
executable, and prunes unused WinUI language folders.

### Release

```powershell
MSBuild .\Ayzit.slnx /t:Build /p:Configuration=Release /p:Platform=x64
```

The Release build is **self‑contained** (`WindowsAppSDKSelfContained=true`,
`WindowsPackageType=None`), so the output folder runs on a clean machine with no Windows
App SDK install. The HLSL shaders are compiled by `FxCompile` (SM 5.1) into embedded
headers under `$(IntDir)CompiledShaders` — there is no loose `.cso` to ship.

The Release configuration also **self‑trims to a runtime‑only payload** (~68 MB, down from
~200 MB): the unused Windows App SDK **AI / ML / Widgets** modules (`onnxruntime.dll`,
`DirectML.dll`, `Microsoft.Windows.AI.*`, …) are no longer referenced, the ~72 MB `.pdb` is
emitted to `x64\Release\Symbols\` instead of the deploy folder (`TrimReleaseOutput`), and
the spare WinUI language packs are pruned to `en‑us` / `tr‑TR` (`TrimUnusedLanguagePacks`).

### Installer (Inno Setup)

The shippable artifact is a single self‑contained `setup.exe` produced with
[Inno Setup 6](https://jrsoftware.org/isinfo.php) from the trimmed Release output — the same
recipe as Talay:

```powershell
# 1. Build the Release payload (self-trims automatically)
MSBuild .\Ayzit.vcxproj /t:Build /p:Configuration=Release /p:Platform=x64

# 2a. Plain (unsigned) installer  ->  installer\Ayzit-Setup-<version>.exe
& "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe" .\Ayzit.iss

# 2b. …or build a code-signed installer in one step (see "Code signing" below)
powershell -ExecutionPolicy Bypass -File .\tools\sign-ayzit.ps1
```

[`Ayzit.iss`](Ayzit.iss) installs to *Program Files*, adds Start‑menu (and optional desktop)
shortcuts, and runs `Ayzit.exe --register-shell` so the install associates **every supported
model type** and adds the *"Convert with Ayzıt"* verb; uninstall runs `--unregister-shell` to
remove them. The compressed installer is ~22 MB.

### Code signing & SmartScreen

An unsigned installer triggers a SmartScreen *"Windows protected your PC"* / *"Unknown
publisher"* warning. The honest picture:

- **No free option gives warning‑free trust for the general public** — that needs a
  CA‑issued code‑signing certificate. The cheapest real route is
  [**Azure Trusted Signing**](https://learn.microsoft.com/azure/trusted-signing/) (~$10/month,
  individual identities supported); an OV/EV certificate from a CA also works.
- [`tools/sign-ayzit.ps1`](tools/sign-ayzit.ps1) signs `Ayzit.exe` and `setup.exe` (SHA‑256 +
  RFC‑3161 timestamp). By default it mints a **self‑signed** certificate (`CN=AnkA
  Interactive`) in your user store and exports the public key to
  `installer\Ayzit-CodeSigning.cer`. Pass `-Pfx <file>` or `-Thumbprint <hex>` to use a real
  certificate instead — the rest of the pipeline is unchanged.
- A **self‑signed** signature clears the warning **only on machines that trust the
  certificate**. To trust it (one‑time, per machine, no admin needed for the user store):

  ```powershell
  Import-Certificate -FilePath installer\Ayzit-CodeSigning.cer -CertStoreLocation Cert:\CurrentUser\Root
  Import-Certificate -FilePath installer\Ayzit-CodeSigning.cer -CertStoreLocation Cert:\CurrentUser\TrustedPublisher
  ```

  Importing into the *CurrentUser* `Root` store raises a one‑time Windows confirmation
  dialog (*"You are about to install a certificate from a certification authority…"*) — click
  **Yes** to accept it. After that the signature validates and the publisher reads *AnkA
  Interactive* instead of *Unknown*. Files downloaded from the internet may still hit
  SmartScreen reputation until a CA‑issued certificate builds reputation — locally built /
  copied installers do not.

---

## Tests

`tests/AyzitTests.vcxproj` is a **GoogleTest** suite covering the framework and the
application: files and settings, localization, shell registration, single‑instance channel,
transport, cameras, animation, model import and conversion, image decoding, Direct2D
overlays, the compositor, and the whole Direct3D 12 renderer (rendered offscreen and read
back). It is part of `Ayzit.slnx`, so the build commands above build it too.

```powershell
# Only the tests (the first call also restores the GoogleTest package)
MSBuild .\tests\AyzitTests.vcxproj /t:Restore,Build /p:RestorePackagesConfig=true /p:SolutionDir="$PWD\" /p:Configuration=Debug /p:Platform=x64

# Run them
.\x64\Debug\AyzitTests\AyzitTests.exe
```

- The production sources are compiled into the test program unchanged. **Seams** replace
  only what a test must not touch: `support/xaml` stands in for WinUI, and `support/win32`
  redirects single Win32 calls (clipboard, printer, cursor, shell) to fakes. The tests never
  change your clipboard, cursor or file associations.
- The renderer tests use the graphics card, or **WARP** without one. In Debug they also fail
  on any error of the Direct3D 12 debug layer, which needs the Windows *Graphics Tools* feature.
- A known defect that cannot be fixed right away gets a test named **`DISABLED_…`** (none at
  the moment). Run those with `--gtest_also_run_disabled_tests`; remove the prefix together
  with the fix.

---

## Installation

### Installer (recommended)

Run **`Ayzit-Setup-<version>.exe`** and follow the wizard. It installs Ayzıt to *Program
Files*, creates Start‑menu (and, if you tick the box, desktop) shortcuts, and registers the
file‑type associations and the *"Convert with Ayzıt"* context‑menu verb. Uninstalling from
**Settings ▸ Apps** removes the program and its shell registrations. (The installer is
self‑signed — see [Code signing & SmartScreen](#code-signing--smartscreen) if Windows shows
an *Unknown publisher* prompt.)

### Portable (no install)

Ayzıt is also **unpackaged and self‑contained**: copy the built output folder anywhere and
run `Ayzit.exe`. On first launch it registers its file‑type associations and the
*"Convert with Ayzıt"* context‑menu verb **per‑user** (HKCU) — no installer or elevation
required — and you can toggle both from **Options**. Running `Ayzit.exe --unregister-shell`
removes them again.

---

## Localization

The UI ships in **English** and **Turkish**. Strings live in `.resw` resources bound at the
XAML layer via `x:Uid`, with code‑behind lookups going through a single
`anka::Core::Localization` facade. The language is auto‑selected from the OS display
language on first run and can be overridden in Options; because the resource system resolves
the language before the first XAML loads, switching it offers a one‑click **restart** that
relaunches into the new language.

---

## Roadmap

- [x] Direct3D 12 deferred PBR renderer (IBL, two lights, two shadow casters, SSAO, bloom, ACES)
- [x] Assimp import (40+ formats) with skeletal animation + a scrubbable transport
- [x] Orbit + free‑fly cameras, orthographic standard views, shading / fill modes
- [x] Model conversion with texture embedding + "Convert with Ayzıt" shell verb
- [x] Single‑instance launch routing, custom‑chrome window, HUD, EN / TR localization
- [x] Threaded present with a frame‑latency waitable swap chain (vsync‑accurate)
- [x] A self‑contained, signed **installer** (Inno Setup) that registers file types + the Convert verb
- [ ] **Hardware ray tracing** (DXR) and **global illumination**
- [ ] A third‑person **Play** mode for walkable scenes
- [ ] Bundled UI fonts

---

## License

Released under the [MIT License](LICENSE). © 2026 AnkA Interactive.
