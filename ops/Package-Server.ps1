# Assemble a VPS-ready distributable TriniM server:
#
#   dist/trinim-server-<version>/
#   ├── trinim-server.exe
#   ├── components.json
#   ├── <20 component DLLs>
#   ├── server.cfg.example
#   ├── server.cfg                       (copied from .example on first start if missing)
#   ├── start.bat / start.sh
#   ├── HOSTING.md
#   ├── resources/                       (empty — operator fills it)
#   └── trinim/
#       ├── scripting/ (resource_init.lua, natives.json)
#       └── system_resources/ (chat, sessionmanager, monitor)
#
# Optionally zips it ready for a VPS extract.
param(
    [string]$Preset  = 'msvc-release',
    [string]$Version = '0.1.0',
    [switch]$Zip,
    [switch]$Clean
)
$ErrorActionPreference = 'Stop'

$root  = Resolve-Path (Join-Path $PSScriptRoot '..')
$bin   = Join-Path $root 'bin'
$exe   = Join-Path $bin 'trinim-server.exe'
if (-not (Test-Path $exe)) {
    throw "trinim-server.exe not found in $bin. Run .\ops\Build.ps1 -Preset $Preset first."
}

$dist = Join-Path $root "dist/trinim-server-$Version"
if ($Clean -and (Test-Path $dist)) { Remove-Item -Recurse -Force $dist }
New-Item -ItemType Directory -Force -Path $dist | Out-Null

# -- binaries ---------------------------------------------------------------
Copy-Item $exe (Join-Path $dist 'trinim-server.exe') -Force
# Every .dll from bin/ except the launcher stuff
$dlls = Get-ChildItem $bin -File -Filter '*.dll' |
    Where-Object { $_.Name -notlike 'TriniHook*' -and $_.Name -notlike 'trinim-launcher*' }
foreach ($d in $dlls) { Copy-Item $d.FullName (Join-Path $dist $d.Name) -Force }

# -- runtime tree ----------------------------------------------------------
Copy-Item -Path (Join-Path $root 'runtime/*') -Destination $dist -Recurse -Force

# -- resources/ shell + readme ---------------------------------------------
$resDir = Join-Path $dist 'resources'
if (-not (Test-Path $resDir)) { New-Item -ItemType Directory -Path $resDir | Out-Null }
@'
Drop your own resources in here. Each needs a `fxmanifest.lua` at its root:

  resources/
    my_gamemode/
      fxmanifest.lua
      server.lua
      client.lua

Then `ensure my_gamemode` in your server.cfg. FiveM `[category]/` wrappers work too.
'@ | Set-Content -LiteralPath (Join-Path $resDir 'README.md') -Encoding utf8

# -- hosting guide ---------------------------------------------------------
@'
# Hosting a TriniM server

This folder is self-contained. Copy it to your VPS (Windows Server, 2019 or later),
open an administrator PowerShell in it, then run `start.bat` — or use `trinim-server.exe
+exec server.cfg` directly.

## Required ports

| Port  | Protocol | Purpose                                        |
|-------|----------|------------------------------------------------|
| 30120 | TCP      | Game session + launcher probe (`"type":"status"`) |

Expose the port in Windows Firewall:

```powershell
New-NetFirewallRule -DisplayName "TriniM" -Direction Inbound -Protocol TCP -LocalPort 30120 -Action Allow
```

If your VPS sits behind a cloud provider's security group, open **TCP 30120** there too.

## Minimum server.cfg

```
endpoint_add_tcp "0.0.0.0:30120"
sv_hostname      "My TriniM Server"
sv_projectDesc   "GTA VI freeroam through vodka"
sv_maxclients    32
sv_gameName      larp
sets mode        "freeroam"

ensure chat
ensure sessionmanager
```

## Autostart on Windows (optional)

Use **Task Scheduler**:
1. Create Task → Triggers: At system startup
2. Actions: Start a program → `C:\TriniM\start.bat`
3. Settings: Restart if the task fails

Or convert to a Windows service with [NSSM](https://nssm.cc):

```powershell
nssm install TriniM C:\TriniM\trinim-server.exe +exec server.cfg
nssm set    TriniM AppDirectory C:\TriniM
nssm start  TriniM
```

## Client side — adding your server

In the TriniM launcher, open **Servers → Add server**, type `your-vps-ip:30120`,
press **Probe**. The dialog shows the live hostname, player count and mode read
from one TCP frame, then **Add** persists it as a favourite.

## Troubleshooting

- `bind() failed (code 10048)` — another process is on the port. Change
  `endpoint_add_tcp` or stop the other process.
- Launcher probe times out from a remote machine — port forward / firewall.
  Test from the VPS itself first with `.\trinim-client.exe --adapter larp 127.0.0.1:30120`.
- `components.json not found` — this folder is incomplete. Re-extract the zip
  in place so the exe is beside `components.json`.

## Logs

The server logs to stdout. `start.bat` keeps the console open; you can also
redirect with `trinim-server.exe +exec server.cfg > server.log 2>&1`.
'@ | Set-Content -LiteralPath (Join-Path $dist 'HOSTING.md') -Encoding utf8

Write-Host "`nbuilt: $dist"
Get-ChildItem $dist -Recurse -File | Measure-Object -Property Length -Sum |
    Select-Object @{N='Files';E={$_.Count}}, @{N='MB';E={[math]::Round($_.Sum / 1MB, 2)}}

if ($Zip) {
    $zipPath = Join-Path $root "dist/trinim-server-$Version.zip"
    if (Test-Path $zipPath) { Remove-Item -Force $zipPath }
    Compress-Archive -Path (Join-Path $dist '*') -DestinationPath $zipPath -CompressionLevel Optimal
    Write-Host "`nzipped: $zipPath"
    Get-Item $zipPath | Select-Object Name,
        @{N='MB';E={[math]::Round($_.Length / 1MB, 2)}},
        LastWriteTime
}
