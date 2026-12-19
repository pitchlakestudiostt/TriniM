# Hosting a TriniM server on a VPS

## 1. Extract

Extract this `server/` folder anywhere on your Windows VPS (Windows Server 2019+ or Windows 10/11 Pro). For example, `C:\TriniM`.

## 2. Open the port

```powershell
New-NetFirewallRule -DisplayName "TriniM" -Direction Inbound -Protocol TCP -LocalPort 30120 -Action Allow
```

Also open **TCP 30120** in your cloud provider's security group or network rules.

## 3. Configure

```powershell
Copy-Item server.cfg.example server.cfg
notepad server.cfg
```

Change at minimum:

- `sv_hostname` - the name players see
- `sv_maxclients` - your capacity
- Optional: `ensure <my_resource>` for any custom resources you drop in `resources/`

## 4. Run

Foreground: `.\start.bat`

As a service with [NSSM](https://nssm.cc):

```powershell
nssm install TriniM C:\TriniM\trinim-server.exe +exec server.cfg
nssm set    TriniM AppDirectory C:\TriniM
nssm start  TriniM
```

## 5. Publish to a directory (optional)

Set these before launch to announce to a `trinim-directory` service every 30 s:

```powershell
$env:TRINIM_DIRECTORY_URL         = "http://directory.example.com:30200"
$env:TRINIM_DIRECTORY_HOST        = "<your public IP>"
$env:TRINIM_DIRECTORY_PORT        = "30120"
$env:TRINIM_DIRECTORY_SECRET      = "any-string-you-pick"
$env:TRINIM_DIRECTORY_HOSTNAME    = "My Server"
$env:TRINIM_DIRECTORY_DESCRIPTION = "GTA VI freeroam"
$env:TRINIM_DIRECTORY_CAPACITY    = "32"
.\start.bat
```

## 6. Clients join

Share `your-vps-ip:30120`. In the TriniM launcher's **Add server** dialog, that address is enough. The launcher probes it and pulls the live name, player count and mode.
