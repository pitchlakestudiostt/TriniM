# TriniM top-level build driver.
#
# Usage:
#   .\ops\Build.ps1                 # msvc-release, incremental
#   .\ops\Build.ps1 -Preset msvc-debug
#   .\ops\Build.ps1 -Clean          # wipe build/ first
param(
    [string]$Preset = 'msvc-release',
    [switch]$Clean,
    [switch]$Configure
)
$ErrorActionPreference = 'Stop'

$root = Resolve-Path (Join-Path $PSScriptRoot '..')
Set-Location $root

# Make sure cl.exe is on PATH. Either the parent shell already set it, or we probe for a
# Visual Studio Developer environment ourselves.
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) {
        throw "vswhere.exe not found. Install Visual Studio 2022 Build Tools (C++ workload)."
    }
    $vsInstall = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -property installationPath | Select-Object -First 1
    if (-not $vsInstall) { throw "No VS installation with MSBuild found." }
    $devShell = Join-Path $vsInstall 'Common7\Tools\Launch-VsDevShell.ps1'
    if (-not (Test-Path $devShell)) { throw "Launch-VsDevShell.ps1 not found at $devShell." }
    Write-Host "entering VS dev shell from $vsInstall"
    & $devShell -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
}

$buildDir = Join-Path $root "build/$Preset"
if ($Clean -and (Test-Path $buildDir)) {
    Write-Host "wiping $buildDir"
    Remove-Item -Recurse -Force $buildDir
}

if ($Configure -or -not (Test-Path (Join-Path $buildDir 'CMakeCache.txt'))) {
    Write-Host "configuring preset $Preset"
    & cmake --preset $Preset
    if ($LASTEXITCODE -ne 0) { throw "cmake configure failed" }
}

Write-Host "building preset $Preset"
& cmake --build --preset $Preset
if ($LASTEXITCODE -ne 0) { throw "cmake build failed" }

$outDir = Join-Path $buildDir 'bin'
if (Test-Path $outDir) {
    Write-Host "`nbuilt binaries:"
    Get-ChildItem $outDir -File | Format-Table Name, Length, LastWriteTime | Out-String | Write-Host
}
