; =====================================================================
;  Ayzit - Inno Setup script
;  Builds a self-contained classic installer (setup.exe) from the
;  Release|x64 self-contained build output. Mirrors Talay's installer.
;
;  Prerequisites, in order:
;    1. Build ->  MSBuild Ayzit.vcxproj /t:Build /p:Configuration=Release /p:Platform=x64
;                 (the Release build self-trims to a runtime-only OutDir via the
;                  TrimReleaseOutput / TrimUnusedLanguagePacks targets in
;                  Ayzit.vcxproj; the .pdb is emitted to x64\Release\Symbols, not
;                  the deploy folder, and the unused AI/ML/Widgets WinApp SDK
;                  modules are no longer referenced so they never stage.)
;    2. Pack  ->  ISCC.exe Ayzit.iss
;  Output: installer\Ayzit-Setup-<version>.exe
;
;  Code signing (optional, removes the "Unknown publisher" warning on machines
;  that trust the certificate). Driven by tools\sign-ayzit.ps1, which signs
;  Ayzit.exe, then compiles this script with the signing hook enabled:
;        ISCC.exe /DSign /Sayzitsign="<signtool> sign ... $f" Ayzit.iss
;  The /DSign define turns on the [Setup] SignTool / SignedUninstaller lines
;  below; the /Sayzitsign=... switch supplies the named sign tool command.
; =====================================================================

#define MyAppName "Ayzit"
#define MyAppVersion "1.0.0"
#define MyAppVersionInfo "1.0.0.0"
#define MyAppPublisher "AnkA Interactive"
#define MyAppExeName "Ayzit.exe"
#define MyAppCopyright "Copyright (C) 2026 AnkA Interactive"
#define SourceDir "x64\Release\Ayzit"

[Setup]
; Stable identity (reused from Package.appxmanifest) so upgrades/uninstall match.
AppId={{a6243844-e965-460a-ace1-75c76671252d}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppCopyright={#MyAppCopyright}
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
UninstallDisplayIcon={app}\{#MyAppExeName}
DisableProgramGroupPage=yes
; Self-contained x64 payload.
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
; Icon shown for setup.exe itself and the uninstaller.
SetupIconFile=Ayzit.ico
OutputDir=installer
OutputBaseFilename=Ayzit-Setup-{#MyAppVersion}
; File properties for setup.exe (so the "Details" tab / UAC prompt name us).
VersionInfoVersion={#MyAppVersionInfo}
VersionInfoCompany={#MyAppPublisher}
VersionInfoProductName={#MyAppName}
VersionInfoProductVersion={#MyAppVersion}
VersionInfoDescription={#MyAppName} Setup
VersionInfoCopyright={#MyAppCopyright}

; Authenticode signing of setup.exe + the uninstaller, enabled by passing
; /DSign to ISCC (tools\sign-ayzit.ps1 does this). The named "ayzitsign" tool is
; supplied on the ISCC command line via /Sayzitsign="...". Left off for a plain
; ISCC run so an unsigned installer still builds without any cert configured.
#ifdef Sign
SignTool=ayzitsign
SignedUninstaller=yes
#endif

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "turkish"; MessagesFile: "compiler:Languages\Turkish.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; The Release build already self-trims to a runtime-only set (TrimReleaseOutput
; + TrimUnusedLanguagePacks in Ayzit.vcxproj). The Excludes are defence-in-depth:
; the dev/metadata files in case those targets are ever disabled, and settings.ini
; so per-user data can never ship if the app was ever run from the build folder.
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion; Excludes: "*.pdb,*.lib,*.exp,*.winmd,Microsoft.UI.Designer.dll,settings.ini"

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
; Shell integration is registered by the app itself, per user under HKCU --
; runasoriginaluser makes the write land in the logged-in user's hive, not the
; elevated admin's. --register-shell lists every supported model type under
; "Open with" AND adds the "Convert with Ayzit" context-menu verb; both are also
; reconciled on every normal start, so the extension list lives only in C++
; (ayzit::Shell + ayzit::Formats).
Filename: "{app}\{#MyAppExeName}"; Parameters: "--register-shell"; Flags: runhidden waituntilterminated runasoriginaluser
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent

[UninstallRun]
; Mirror of the [Run] hook: removes the "Convert with Ayzit" verb and the
; per-user "Open with" registration before the files go.
Filename: "{app}\{#MyAppExeName}"; Parameters: "--unregister-shell"; Flags: runhidden waituntilterminated; RunOnceId: "AyzitUnregisterShell"
