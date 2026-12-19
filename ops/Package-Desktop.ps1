# Assemble every shippable TriniM artifact into a cleanly separated folder on the
# Desktop, then zip the whole thing.
param(
    [string]$Version = '0.1.0'
)
$ErrorActionPreference = 'Stop'

$root     = Resolve-Path (Join-Path $PSScriptRoot '..')
$bin      = Join-Path $root 'bin'
$readmes  = Join-Path $PSScriptRoot 'desktop-pkg'

foreach ($required in 'trinim-launcher.exe','trinim-server.exe','trinim-client.exe','trinim-directory.exe','TriniHook.dll') {
    if (-not (Test-Path (Join-Path $bin $required))) {
        throw "$required missing in $bin. Build everything first (ops\Build.ps1 and ops\Run-Launcher.ps1 -Exe)."
    }
}

$desktop = [Environment]::GetFolderPath('Desktop')
$stage   = Join-Path $desktop "TriniM-$Version"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Path $stage | Out-Null

# -------------------- launcher --------------------
$launcher = Join-Path $stage 'launcher'
New-Item -ItemType Directory -Path $launcher | Out-Null
Copy-Item (Join-Path $bin 'trinim-launcher.exe') $launcher
Copy-Item (Join-Path $bin 'TriniHook.dll')      $launcher
Copy-Item (Join-Path $readmes 'README-launcher.md') (Join-Path $launcher 'README.md')

# -------------------- server --------------------
$server = Join-Path $stage 'server'
New-Item -ItemType Directory -Path $server | Out-Null
Copy-Item (Join-Path $bin 'trinim-server.exe') $server
Get-ChildItem $bin -File -Filter '*.dll' |
    Where-Object { $_.Name -notlike 'TriniHook*' } |
    ForEach-Object { Copy-Item $_.FullName $server }
Copy-Item -Path (Join-Path $root 'runtime/*') -Destination $server -Recurse -Force

$resDir = Join-Path $server 'resources'
if (-not (Test-Path $resDir)) { New-Item -ItemType Directory -Path $resDir | Out-Null }
Set-Content -LiteralPath (Join-Path $resDir 'README.md') -Encoding utf8 -Value @'
Drop your own resources in here. Each needs a fxmanifest.lua at its root.
Then add `ensure <name>` to server.cfg. FiveM-style `[category]/` wrappers work too.
'@

Copy-Item (Join-Path $readmes 'README-server.md') (Join-Path $server 'README.md')
Copy-Item (Join-Path $readmes 'HOSTING.md')       (Join-Path $server 'HOSTING.md')

# -------------------- directory --------------------
$dir = Join-Path $stage 'directory'
New-Item -ItemType Directory -Path $dir | Out-Null
Copy-Item (Join-Path $bin 'trinim-directory.exe') $dir
Copy-Item (Join-Path $readmes 'README-directory.md') (Join-Path $dir 'README.md')

# -------------------- client --------------------
$client = Join-Path $stage 'client'
New-Item -ItemType Directory -Path $client | Out-Null
Copy-Item (Join-Path $bin 'trinim-client.exe') $client
Copy-Item (Join-Path $readmes 'README-client.md') (Join-Path $client 'README.md')

# -------------------- hook --------------------
$hook = Join-Path $stage 'hook'
New-Item -ItemType Directory -Path $hook | Out-Null
Copy-Item (Join-Path $bin 'TriniHook.dll') $hook
Copy-Item (Join-Path $readmes 'README-hook.md') (Join-Path $hook 'README.md')

# -------------------- top-level README --------------------
Copy-Item (Join-Path $readmes 'README-top.md') (Join-Path $stage 'README.md')

# -------------------- summary --------------------
Write-Host ""
Write-Host "Staged TriniM-$Version to Desktop:"
Get-ChildItem $stage -Directory | ForEach-Object {
    $size = (Get-ChildItem $_.FullName -Recurse -File | Measure-Object -Property Length -Sum).Sum
    "{0,-12} {1,10:N1} MB" -f $_.Name, ($size / 1MB) | Write-Host
}

# -------------------- zip --------------------
$zipPath = Join-Path $desktop "TriniM-$Version.zip"
if (Test-Path $zipPath) { Remove-Item -Force $zipPath }
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zipPath -CompressionLevel Optimal

$zi = Get-Item $zipPath
Write-Host ""
Write-Host ("Folder: {0}" -f $stage)
Write-Host ("Zip:    {0}  ({1:N1} MB)" -f $zi.FullName, ($zi.Length / 1MB))
