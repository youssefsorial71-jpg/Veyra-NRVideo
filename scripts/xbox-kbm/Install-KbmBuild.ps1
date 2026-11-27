<#
.SYNOPSIS
Installs the Xbox keyboard-and-mouse build of Veyra next to the official release, without touching the
official copy.

.DESCRIPTION
1. Checks the build download against its SHA256SUMS.txt.
2. Finds the official program folder: the official ZIP and the official installer both keep it in
   versions\<version> under the Veyra folder (Veyra.exe there is only a launcher and updater).
3. Copies that program folder to a new folder (only the first time).
4. Extracts the build over the copy, so the official GPU runtimes (DLSS, XeSS) are kept and the program,
   QML and shaders are replaced.
The copy runs on its own: Veyra's launcher and auto-updater never touch it. Run the script again with a
newer build to update the copy.

.PARAMETER Official
The official Veyra folder from github.com/Likely7/Veyra-NRVideo releases: the extracted ZIP's folder (with
Veyra.exe and a versions folder), the installer's folder (by default %LOCALAPPDATA%\Programs\Veyra (NVIDIA)),
or a folder that has veyra_qml_ui.exe directly.

.PARAMETER Build
The "veyra-xbox-kbm.zip" artifact from GitHub Actions (or the Veyra-xbox-kbm-*.zip inside it).

.PARAMETER Target
Where the keyboard-and-mouse copy goes. Default: "Veyra-KBM" next to the official folder.

.EXAMPLE
powershell -ExecutionPolicy Bypass -File .\Install-KbmBuild.ps1 -Official "C:\Games\Veyra" -Build "$env:USERPROFILE\Downloads\veyra-xbox-kbm.zip"
.EXAMPLE
powershell -ExecutionPolicy Bypass -File .\Install-KbmBuild.ps1 -Official "$env:LOCALAPPDATA\Programs\Veyra (NVIDIA)" -Build "$env:USERPROFILE\Downloads\veyra-xbox-kbm.zip"
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Official,
    [Parameter(Mandatory = $true)][string]$Build,
    [string]$Target = ""
)
$ErrorActionPreference = "Stop"

function Fail([string]$Message) { Write-Host "ERROR: $Message" -ForegroundColor Red; exit 1 }

$Official = (Resolve-Path -LiteralPath $Official).Path.TrimEnd('\')
# The program folder: the one holding veyra_qml_ui.exe.
$program = $null
if (Test-Path -LiteralPath (Join-Path $Official "veyra_qml_ui.exe")) {
    $program = $Official
} elseif (Test-Path -LiteralPath (Join-Path $Official "versions")) {
    # current-version.txt names the active version folder; otherwise take the newest one with the player.
    $state = Join-Path $Official "current-version.txt"
    if (Test-Path -LiteralPath $state) {
        $current = (Get-Content -LiteralPath $state -TotalCount 1).Trim()
        $candidate = Join-Path (Join-Path $Official "versions") $current
        if ($current -and (Test-Path -LiteralPath (Join-Path $candidate "veyra_qml_ui.exe"))) { $program = $candidate }
    }
    if (-not $program) {
        $newest = Get-ChildItem -LiteralPath (Join-Path $Official "versions") -Directory |
            Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName "veyra_qml_ui.exe") } |
            Sort-Object { try { [version](($_.Name -split '-')[0]) } catch { [version]'0.0.0' } } -Descending |
            Select-Object -First 1
        if ($newest) { $program = $newest.FullName }
    }
}
if (-not $program) {
    Fail "No Veyra program found in $Official. Point -Official at the extracted official Veyra folder (the one with Veyra.exe and a versions folder)."
}
Write-Host "Official program folder: $program"
$Build = (Resolve-Path -LiteralPath $Build).Path
if (-not $Target) { $Target = Join-Path (Split-Path -Parent $Official) "Veyra-KBM" }
$fullTarget = [IO.Path]::GetFullPath($Target).TrimEnd('\')
if ($fullTarget -eq $Official -or $fullTarget -eq $program -or $fullTarget.StartsWith($Official + '\', [StringComparison]::OrdinalIgnoreCase)) {
    Fail "-Target must be outside the official Veyra folder."
}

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
        Write-Host "Copying the official Veyra program to $Target (first time only)..."
        Copy-Item -LiteralPath $program -Destination $Target -Recurse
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
