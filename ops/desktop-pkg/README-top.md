# TriniM

A FiveM-lineage multiplayer platform for the Xbox Series title through [vodka](https://github.com/skuza-oss/vodka). This zip contains every shippable component separated by role.

## Contents

| Folder     | What it is                                                      |
|------------|------------------------------------------------------------------|
| launcher/  | Desktop launcher (double-click to open)                         |
| server/    | Self-contained dedicated server (drop on a VPS, open TCP 30120) |
| directory/ | Central server catalog (hostable alongside the server or alone) |
| client/    | Standalone native join driver (debugging / scripting)           |
| hook/      | TriniHook.dll (manual install reference)                        |

## Quick start - joining a server

1. Open `launcher\trinim-launcher.exe`
2. **Installations** -> **Re-detect**. Point at your vodka and game folders.
3. **Servers** -> **Add server** with `your-server:30120`, press **Probe**, press **Add**.
4. **Home** -> **Join**.

## Quick start - hosting a server

1. Extract `server/` to any folder on a Windows VPS.
2. Open TCP 30120 in Windows Firewall and your cloud security group.
3. `copy server.cfg.example server.cfg`, edit `sv_hostname`.
4. `start.bat`.

See each folder's README for details. Source + the directory service's sources are at https://github.com/pitchlakestudiostt/TriniM.
