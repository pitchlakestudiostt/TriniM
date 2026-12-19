# Start a local TriniM dev server against data/server.toml + data/gameplay.toml.
#
# Usage:
#   .\ops\Start-TriniM.ps1                # msvc-release server
#   .\ops\Start-TriniM.ps1 -Preset msvc-debug
#   .\ops\Start-TriniM.ps1 -ServerToml path\to\server.toml -GameplayToml path\to\gameplay.toml
param(
    [string]$Preset = 'msvc-release',
    [string]$ServerToml,
    [string]$GameplayToml
)
$ErrorActionPreference = 'Stop'

$root = Resolve-Path (Join-Path $PSScriptRoot '..')
$exe = Join-Path $root "build/$Preset/bin/trinim-server.exe"
if (-not (Test-Path $exe)) {
    throw "server not built. Run .\ops\Build.ps1 -Preset $Preset first."
}

if (-not $ServerToml)  { $ServerToml  = Join-Path $root 'data/server.toml' }
if (-not $GameplayToml){ $GameplayToml = Join-Path $root 'data/gameplay.toml' }

Write-Host "launching $exe"
Write-Host "  server:   $ServerToml"
Write-Host "  gameplay: $GameplayToml`n"
& $exe $ServerToml $GameplayToml
exit $LASTEXITCODE
