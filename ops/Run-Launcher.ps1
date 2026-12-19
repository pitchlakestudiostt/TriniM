# The one-click way to run the TriniM launcher window.
#
# First run compiles the Tauri backend (cargo downloads crates — up to 5 min).
# Every run after that is seconds because incremental builds + the cached deps.
#
#   .\ops\Run-Launcher.ps1           # dev mode (hot reload, dev tools)
#   .\ops\Run-Launcher.ps1 -Exe      # release exe only (fast, no installer)   → target\release\trinim-launcher.exe
#   .\ops\Run-Launcher.ps1 -Build    # release exe + MSI/NSIS installers       → target\release\bundle\**
param([switch]$Build, [switch]$Exe)
$ErrorActionPreference = 'Stop'

$root = Resolve-Path (Join-Path $PSScriptRoot '..')
Set-Location (Join-Path $root 'launcher')

# Refresh PATH from the registry so freshly-installed Rust/pnpm are visible.
$env:Path = [Environment]::GetEnvironmentVariable('Path','Machine') + ';' +
            [Environment]::GetEnvironmentVariable('Path','User')

# Enter the VS dev shell so Rust finds MSVC for `cl.exe` / `link.exe`.
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vcvars = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
    if (-not (Test-Path $vcvars)) { throw "Install Visual Studio Build Tools (C++ workload) first." }
    $lines = cmd.exe /d /s /c "`"$vcvars`" >NUL && set"
    foreach ($line in $lines) {
        if ($line -match '^(?<n>[^=]+)=(?<v>.*)$') {
            [Environment]::SetEnvironmentVariable($matches['n'], $matches['v'])
        }
    }
}

$pnpm = Get-Command pnpm.cmd -ErrorAction SilentlyContinue
$runner = if ($pnpm) { 'pnpm' } else { 'npm' }

if (-not (Test-Path 'node_modules')) {
    Write-Host "installing launcher dependencies with $runner..."
    if ($pnpm) { & pnpm install } else { & npm install }
    if ($LASTEXITCODE -ne 0) { throw "frontend install failed" }
}

if ($Build -or $Exe) {
    $flags = if ($Exe) { @('--no-bundle') } else { @() }
    Write-Host "building release launcher — this takes a couple of minutes the first time."
    if ($pnpm) { & pnpm tauri build @flags } else { & npx tauri build @flags }
    if ($LASTEXITCODE -ne 0) { throw "tauri build failed" }
    $outDir = Join-Path $root 'launcher\src-tauri\target\release'
    $launcherExe = Join-Path $outDir 'trinim-launcher.exe'

    # Mirror the launcher into <repo-root>/bin/ beside the C++ binaries.
    $binDir = Join-Path $root 'bin'
    if (-not (Test-Path $binDir)) { New-Item -ItemType Directory -Path $binDir | Out-Null }
    if (Test-Path $launcherExe) { Copy-Item $launcherExe (Join-Path $binDir 'trinim-launcher.exe') -Force }

    Write-Host "`nbinaries:"
    Get-ChildItem $binDir -File | Sort-Object Name | Format-Table Name,Length,LastWriteTime

    if ($Build) {
        $bundleDir = Join-Path $outDir 'bundle'
        if (Test-Path $bundleDir) {
            Write-Host "`ninstallers:"
            Get-ChildItem $bundleDir -Recurse -File -Include *.msi,*.exe | Format-Table Name,Length
        }
    }
} else {
    Write-Host "starting launcher in dev mode — ctrl+c to stop"
    if ($pnpm) { & pnpm tauri dev } else { & npx tauri dev }
}
