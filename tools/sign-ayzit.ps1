<#
.SYNOPSIS
    Code-sign Ayzit.exe and build a signed setup.exe.

.DESCRIPTION
    One-shot helper that Authenticode-signs the Release Ayzit.exe and then
    compiles Ayzit.iss with Inno Setup so the produced installer (and its
    embedded uninstaller) are signed too. All signatures are SHA-256 with an
    RFC-3161 timestamp, so they keep verifying after the certificate expires.

    Three certificate sources, in priority order:
      -Pfx <file> [-PfxPassword <pwd>]   a real / purchased certificate file
      -Thumbprint <hex>                  an existing cert in CurrentUser\My
      (default)                          a self-signed cert "CN=<Subject>",
                                         created in CurrentUser\My if missing

    A self-signed signature removes the "Unknown publisher" warning ONLY on
    machines that trust the certificate. The script exports the public key to a
    .cer next to the installer; import it once (per machine) into
    "Trusted Root Certification Authorities" + "Trusted Publishers" to make the
    signature validate. The public internet still needs a CA-issued certificate
    (e.g. Azure Trusted Signing) for warning-free SmartScreen trust.

.EXAMPLE
    # Self-signed: sign Ayzit.exe, build + sign installer\Ayzit-Setup-1.0.0.exe,
    # export installer\Ayzit-CodeSigning.cer.
    powershell -ExecutionPolicy Bypass -File tools\sign-ayzit.ps1

.EXAMPLE
    # Use a purchased certificate instead. NOTE: -PfxPassword is a plain string and
    # is passed to signtool on the command line (visible to local processes) --
    # prefer a passwordless cert, or a -Thumbprint of a cert already in your store.
    tools\sign-ayzit.ps1 -Pfx C:\certs\ayzit.pfx -PfxPassword 'p@ssw0rd'
#>
[CmdletBinding()]
param(
    [string] $Configuration = 'Release',
    [string] $Subject       = 'AnkA Interactive',
    [string] $Thumbprint,
    [string] $Pfx,
    [string] $PfxPassword,
    [string] $TimestampUrl  = 'http://timestamp.digicert.com',
    [string] $IsccPath,
    [string] $ExportCertPath,
    [switch] $SkipInstaller
)

$ErrorActionPreference = 'Stop'
$root    = Split-Path -Parent $PSScriptRoot          # repo root (parent of tools\)
$exePath = Join-Path $root "x64\$Configuration\Ayzit\Ayzit.exe"
$issPath = Join-Path $root 'Ayzit.iss'

# --- tool discovery ---------------------------------------------------------

function Resolve-SignTool {
    $kits = "${env:ProgramFiles(x86)}\Windows Kits\10\bin"
    $hit  = Get-ChildItem -Path $kits -Recurse -Filter signtool.exe -ErrorAction SilentlyContinue |
            Where-Object FullName -like '*\x64\signtool.exe' |
            Sort-Object FullName -Descending | Select-Object -First 1

    if ($hit) { return $hit.FullName }
    $cmd = Get-Command signtool.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    throw 'signtool.exe not found. Install the Windows 10/11 SDK (Signing Tools).'
}

function Resolve-Iscc {
    if ($IsccPath) { return $IsccPath }

    $candidates = @(
        "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
        "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
        "$env:ProgramFiles\Inno Setup 6\ISCC.exe")

    $hit = $candidates | Where-Object { Test-Path $_ } | Select-Object -First 1
    if ($hit) { return $hit }

    throw 'ISCC.exe (Inno Setup 6) not found. Install it, or pass -IsccPath.'
}

# --- certificate ------------------------------------------------------------

# Find a code-signing cert in CurrentUser\My by subject, or mint a self-signed
# one valid for five years. Returns the certificate object.
function Get-SelfSignedCert {
    $subjectDn  = "CN=$Subject"
    $codeSignOid = '1.3.6.1.5.5.7.3.3'   # locale-independent (FriendlyName is localized on non-English Windows)
    $existing   = Get-ChildItem Cert:\CurrentUser\My |
                  Where-Object { $_.Subject -eq $subjectDn -and $_.HasPrivateKey -and
                                 $_.EnhancedKeyUsageList.ObjectId -contains $codeSignOid } |
                  Sort-Object NotAfter -Descending | Select-Object -First 1

    if ($existing) {
        Write-Host "Using existing self-signed cert $($existing.Thumbprint)"
        return $existing
    }

    Write-Host "Creating self-signed code-signing cert '$subjectDn' (valid 5 years)..."
    return New-SelfSignedCertificate -Type CodeSigningCert -Subject $subjectDn `
        -KeyUsage DigitalSignature -FriendlyName "Ayzit Code Signing (self-signed)" `
        -CertStoreLocation Cert:\CurrentUser\My -KeyExportPolicy Exportable `
        -NotAfter (Get-Date).AddYears(5)
}

# Build the signtool arguments that select the certificate, shared by the
# direct exe signing and the Inno SignTool command.
function Get-CertSelector {
    if ($Pfx) {
        $args = @('/f', $Pfx)
        if ($PfxPassword) { $args += @('/p', $PfxPassword) }
        return $args
    }
    return @('/sha1', $script:Thumbprint)
}

# --- signing ----------------------------------------------------------------

function Invoke-SignFile([string] $file) {
    $sel = Get-CertSelector
    & $script:signtool sign /fd SHA256 @sel /tr $TimestampUrl /td SHA256 $file
    if ($LASTEXITCODE -ne 0) { throw "signtool failed on $file (exit $LASTEXITCODE)." }
}

# Compile Ayzit.iss with the SignTool hook on. The literal tokens $q (-> a quote)
# and $f (-> the file being signed, which Inno auto-quotes) are expanded by Inno,
# not PowerShell, so they stay inside single-quoted strings; only discovered
# paths/values are spliced in. File arguments (the signtool path, and a -Pfx path
# / password) are wrapped in $q so embedded spaces survive Inno's command split.
# NOTE: a -Pfx password lands on signtool's command line (visible to local
# processes); prefer a passwordless cert or a store -Thumbprint for real certs.
function Build-SignedInstaller {
    if ($Pfx) {
        $sel = '/f $q' + $Pfx + '$q'
        if ($PfxPassword) { $sel += ' /p $q' + $PfxPassword + '$q' }
    } else {
        $sel = '/sha1 ' + $script:Thumbprint
    }

    $cmd  = '$q' + $script:signtool + '$q sign /fd SHA256 ' + $sel +
            ' /tr ' + $TimestampUrl + ' /td SHA256 $f'
    $sArg = '/Sayzitsign=' + $cmd

    Write-Host "Compiling + signing installer via $($script:iscc)..."
    & $script:iscc '/DSign' $sArg $issPath
    if ($LASTEXITCODE -ne 0) { throw "ISCC failed (exit $LASTEXITCODE)." }
}

function Export-PublicCert([string] $thumb) {
    if (-not $ExportCertPath) {
        $ExportCertPath = Join-Path $root 'installer\Ayzit-CodeSigning.cer'
    }
    $dir = Split-Path $ExportCertPath
    if ($dir) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
    Export-Certificate -Cert "Cert:\CurrentUser\My\$thumb" -FilePath $ExportCertPath -Type CERT | Out-Null
    Write-Host "Exported public certificate -> $ExportCertPath"
}

# --- run --------------------------------------------------------------------

if (-not (Test-Path $exePath)) {
    throw "Not found: $exePath`nBuild the $Configuration|x64 configuration first."
}

$script:signtool = Resolve-SignTool

$minted = $false
if (-not $Pfx -and -not $Thumbprint) {
    $cert       = Get-SelfSignedCert
    $Thumbprint = $cert.Thumbprint
    $minted     = $true
}

Write-Host "Signing $exePath ..."
Invoke-SignFile $exePath

# Only the cert we minted is guaranteed to live in CurrentUser\My; export its
# public key so other machines can trust it. A user-supplied -Thumbprint may live
# in any store, so leave its export to the caller.
if ($minted) { Export-PublicCert $Thumbprint }

if (-not $SkipInstaller) {
    $script:iscc = Resolve-Iscc
    Build-SignedInstaller
}

$sig = Get-AuthenticodeSignature $exePath
Write-Host ''
Write-Host "Done. Ayzit.exe signature: $($sig.Status) - signer $($sig.SignerCertificate.Subject)"
if ($sig.Status -ne 'Valid') {
    Write-Host 'Status is not "Valid" because the self-signed root is not trusted yet.'
    Write-Host 'Import installer\Ayzit-CodeSigning.cer into "Trusted Root Certification'
    Write-Host 'Authorities" and "Trusted Publishers" to make the signature validate.'
}
