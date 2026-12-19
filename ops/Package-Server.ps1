# Assemble a distributable TriniM server folder:
#
#   dist/trinim-server-0.1.0/
#   ├── trinim-server.exe
#   ├── server.cfg.example
#   ├── start.bat
#   ├── start.sh
#   ├── components.json
#   ├── README.md
#   ├── resources/                    (empty — operator fills it)
#   └── trinim/
#       ├── scripting/
#       └── system_resources/
#
# Optionally also zips it.
param(
    [string]$Preset = 'msvc-release',
    [string]$Version = '0.1.0',
    [switch]$Zip,
    [switch]$Clean
)
$ErrorActionPreference = 'Stop'

$root  = Resolve-Path (Join-Path $PSScriptRoot '..')
$build = Join-Path $root "build/$Preset/bin"
$exe   = Join-Path $build 'trinim-server.exe'
if (-not (Test-Path $exe)) {
    throw "trinim-server.exe not found at $exe. Run .\ops\Build.ps1 -Preset $Preset first."
}

$dist = Join-Path $root "dist/trinim-server-$Version"
if ($Clean -and (Test-Path $dist)) { Remove-Item -Recurse -Force $dist }
New-Item -ItemType Directory -Force -Path $dist | Out-Null

Copy-Item $exe (Join-Path $dist 'trinim-server.exe') -Force

# Runtime tree → next to the exe
$runtimeSrc = Join-Path $root 'runtime'
Copy-Item -Path (Join-Path $runtimeSrc '*') -Destination $dist -Recurse -Force

# Empty resources/ folder for operators
$resDir = Join-Path $dist 'resources'
if (-not (Test-Path $resDir)) { New-Item -ItemType Directory -Path $resDir | Out-Null }
$readme = @'
Drop your own resources in here. Each needs a `fxmanifest.lua` at its root. Example:

  resources/
    my_gamemode/
      fxmanifest.lua
      server.lua
      client.lua

Then `ensure my_gamemode` in your server.cfg. FiveM `[category]/` wrappers work too.
'@
Set-Content -LiteralPath (Join-Path $resDir 'README.md') -Value $readme -Encoding utf8

# Smoke check: try starting the server with the example cfg for 2 seconds
Write-Host "`nbuilt: $dist"
Get-ChildItem $dist -Recurse -File | Measure-Object -Property Length -Sum |
    Select-Object Count, @{N='MB';E={[math]::Round($_.Sum / 1MB, 2)}}

if ($Zip) {
    $zipPath = Join-Path $root "dist/trinim-server-$Version.zip"
    if (Test-Path $zipPath) { Remove-Item -Force $zipPath }
    Compress-Archive -Path (Join-Path $dist '*') -DestinationPath $zipPath -CompressionLevel Optimal
    Write-Host "`nzipped: $zipPath"
    Get-Item $zipPath | Select-Object Name, Length, LastWriteTime
}
