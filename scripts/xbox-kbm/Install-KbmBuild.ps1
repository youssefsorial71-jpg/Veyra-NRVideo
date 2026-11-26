<#
.SYNOPSIS
Installs the Xbox keyboard-and-mouse build of Veyra next to the official release, without touching the
official copy.

.DESCRIPTION
1. Checks the build download against its SHA256SUMS.txt.
2. Copies the official Veyra folder to a new folder (only the first time).
3. Extracts the build over that copy, so the official GPU runtimes (DLSS, XeSS) are kept and the program,
   QML and shaders are replaced.
Run it again with a newer build to update the copy.

.PARAMETER Official
The official Veyra folder (the one with veyra_qml_ui.exe), from github.com/Likely7/Veyra-NRVideo releases.

.PARAMETER Build
The "veyra-xbox-kbm.zip" artifact from GitHub Actions (or the Veyra-xbox-kbm-*.zip inside it).

.PARAMETER Target
Where the keyboard-and-mouse copy goes. Default: "Veyra-KBM" next to the official folder.

.EXAMPLE
powershell -ExecutionPolicy Bypass -File .\Install-KbmBuild.ps1 -Official "C:\Games\Veyra" -Build "$env:USERPROFILE\Downloads\veyra-xbox-kbm.zip"
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Official,
    [Parameter(Mandatory = $true)][string]$Build,
    [string]$Target = ""
)
$ErrorActionPreference = "Stop"

function Fail([string]$Message) { Write-Host "ERROR: $Message" -ForegroundColor Red; exit 1 }

$Official = (Resolve-Path -LiteralPath $Official).Path
if (-not (Test-Path -LiteralPath (Join-Path $Official "veyra_qml_ui.exe"))) {
    Fail "$Official has no veyra_qml_ui.exe. Point -Official at the extracted official Veyra folder."
}
$Build = (Resolve-Path -LiteralPath $Build).Path
if (-not $Target) { $Target = Join-Path (Split-Path -Parent $Official) "Veyra-KBM" }
if ([IO.Path]::GetFullPath($Target).TrimEnd('\') -eq $Official.TrimEnd('\')) { Fail "-Target must not be the official folder." }

# Veyra must not be running from the target (its files would be locked).
$running = Get-Process -Name veyra_qml_ui -ErrorAction SilentlyContinue | Where-Object {
    $_.Path -and $_.Path.StartsWith([IO.Path]::GetFullPath($Target), [StringComparison]::OrdinalIgnoreCase)
}
if ($running) { Fail "Close Veyra (running from $Target) first." }

$work = Join-Path ([IO.Path]::GetTempPath()) ("veyra-kbm-" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $work | Out-Null
try {
    # The artifact ZIP holds the build ZIP and SHA256SUMS.txt; accept either.
    $inner = $null
    $sums = $null
    if ((Split-Path -Leaf $Build) -like "Veyra-xbox-kbm-*.zip") {
        $inner = $Build
        $candidate = Join-Path (Split-Path -Parent $Build) "SHA256SUMS.txt"
        if (Test-Path -LiteralPath $candidate) { $sums = $candidate }
    } else {
        $outer = Join-Path $work "artifact"
        Expand-Archive -LiteralPath $Build -DestinationPath $outer
        $inner = Get-ChildItem -LiteralPath $outer -Filter "Veyra-xbox-kbm-*.zip" | Select-Object -First 1 -ExpandProperty FullName
        if (-not $inner) { Fail "$Build does not contain a Veyra-xbox-kbm-*.zip. Is it the veyra-xbox-kbm artifact?" }
        $candidate = Join-Path $outer "SHA256SUMS.txt"
        if (Test-Path -LiteralPath $candidate) { $sums = $candidate }
    }

    $name = Split-Path -Leaf $inner
    $hash = (Get-FileHash -LiteralPath $inner -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($sums) {
        $line = Get-Content -LiteralPath $sums | Where-Object { $_ -match ("\s" + [regex]::Escape($name) + "$") } | Select-Object -First 1
        if (-not $line) { Fail "SHA256SUMS.txt has no line for $name." }
        $expected = ($line -split "\s+")[0].ToLowerInvariant()
        if ($expected -ne $hash) { Fail "Hash mismatch for $name. Expected $expected, got $hash. Download the artifact again." }
        Write-Host "Hash OK: $hash  $name" -ForegroundColor Green
    } else {
        Write-Host "No SHA256SUMS.txt found next to $name; compare this hash with the Actions log yourself: $hash" -ForegroundColor Yellow
    }

    $extracted = Join-Path $work "build"
    Expand-Archive -LiteralPath $inner -DestinationPath $extracted
    $root = Get-ChildItem -LiteralPath $extracted -Directory | Select-Object -First 1 -ExpandProperty FullName
    if (-not $root -or -not (Test-Path -LiteralPath (Join-Path $root "veyra_qml_ui.exe"))) { Fail "The build ZIP does not contain veyra_qml_ui.exe." }

    if (-not (Test-Path -LiteralPath $Target)) {
        Write-Host "Copying the official Veyra to $Target (first time only)..."
        Copy-Item -LiteralPath $Official -Destination $Target -Recurse
    } else {
        Write-Host "Updating the existing copy in $Target."
    }

    Write-Host "Installing the keyboard-and-mouse build over the copy..."
    # The official qml\Veyra folder is replaced as a whole: a stale official QML file must not mix with the new ones.
    $qml = Join-Path $Target "qml\Veyra"
    if (Test-Path -LiteralPath $qml) { Remove-Item -LiteralPath $qml -Recurse -Force }
    Get-ChildItem -LiteralPath $root -Force | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination $Target -Recurse -Force
    }
    Get-ChildItem -LiteralPath $Target -Recurse -File | Unblock-File

    Write-Host ""
    Write-Host "Done. Start: $(Join-Path $Target 'veyra_qml_ui.exe')" -ForegroundColor Green
    Write-Host "Then: Xbox -> turn on 'Keyboard and mouse' -> start the stream -> click the picture."
    Write-Host "Guide: $(Join-Path $Target 'XBOX-KBM-README.md')"
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
