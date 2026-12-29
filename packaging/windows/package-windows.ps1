# Build a portable Windows 11 ZIP package for GladMediaGen (MSVC + windeployqt + Qt Multimedia).
# Run from an MSVC x64 developer shell with Qt 6.10.3 installed.
#
# Usage:
#   pwsh packaging/windows/package-windows.ps1 -QtPrefix "C:\Qt\6.10.3\msvc2022_64"

param(
    [Parameter(Mandatory = $true)]
    [string]$QtPrefix,
    [string]$BuildDir = "build/windows-release",
    [string]$OutDir = "dist/windows"
)

$ErrorActionPreference = "Stop"
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$Version = "0.1.0"
$CmakeFile = Get-Content (Join-Path $RepoRoot "CMakeLists.txt") -Raw
if ($CmakeFile -match 'VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)') {
    $Version = $Matches[1]
}

$WinDeployQt = Join-Path $QtPrefix "bin\windeployqt.exe"
if (-not (Test-Path $WinDeployQt)) {
    throw "windeployqt.exe not found at $WinDeployQt"
}

cmake -S $RepoRoot -B (Join-Path $RepoRoot $BuildDir) -G Ninja `
    -DCMAKE_BUILD_TYPE=Release `
    -DCMAKE_PREFIX_PATH="$QtPrefix" `
    -DBUILD_TESTING=OFF

cmake --build (Join-Path $RepoRoot $BuildDir) --target gladmediagen

$Stage = Join-Path $RepoRoot "$OutDir\GladMediaGen-$Version-windows-x64"
if (Test-Path $Stage) { Remove-Item -Recurse -Force $Stage }
New-Item -ItemType Directory -Force -Path $Stage | Out-Null

$ExeSrc = Join-Path $RepoRoot "$BuildDir\bin\gladmediagen.exe"
if (-not (Test-Path $ExeSrc)) {
    throw "Built binary not found at $ExeSrc"
}
Copy-Item $ExeSrc (Join-Path $Stage "gladmediagen.exe")
Copy-Item (Join-Path $RepoRoot "LICENSE") (Join-Path $Stage "LICENSE")
Copy-Item (Join-Path $RepoRoot "THIRD_PARTY_NOTICES.md") (Join-Path $Stage "THIRD_PARTY_NOTICES.md")

& $WinDeployQt --release --qmldir (Join-Path $RepoRoot "src\qml") (Join-Path $Stage "gladmediagen.exe")
if ($LASTEXITCODE -ne 0) {
    throw "windeployqt failed with exit code $LASTEXITCODE"
}

$ZipPath = Join-Path $RepoRoot "$OutDir\GladMediaGen-$Version-windows-x64.zip"
if (Test-Path $ZipPath) { Remove-Item -Force $ZipPath }
Compress-Archive -Path $Stage -DestinationPath $ZipPath
Write-Host "==> Windows package ready: $ZipPath"
