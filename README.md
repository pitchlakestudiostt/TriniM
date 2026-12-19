# TriniM

A multiplayer platform in the SixM / FiveM lineage. Same architecture as SixM, built from
scratch under our own name: native launcher (WebView2) → native client (CLI driver) → game
extension (in-process hook DLL) → dedicated server (Lua scripted, SQLite-backed, TLS-pinned).

## Layout

```
TriniM/
├── launcher/        trinim_launcher.exe — WebView2 host + JSON-RPC backend
├── client/          trinim-client.exe   — one process per Join
├── server/          trinim-server.exe   — dedicated server, Lua resources, SQLite
├── shared/          cross-cutting types (protocol, permissions)
├── adapters/        per-game adapters (hook DLL, ASI callback)
├── resources/       default server-side Lua resources
├── data/            default server.toml + gameplay.toml + runtime-capabilities.json
├── hosts/           host-profiles.json + per-build host-files SHA-256 lists
├── ui_host/         CEF in-game overlay host (brought in later)
├── notices/         third-party attribution
├── ops/             PowerShell orchestration (prepare host, start, package test)
├── tools/           dev-time scripts (manifest gen, host-file gen)
└── docs/            specs we write for ourselves
```

Namespace: Lua API is `trinim.*`. Launcher bridge methods are `launcher.*` (identical to
SixM). Resources are `trinim.<name>` (SixM uses `gameplay.*` and `online.*`; our naming can
diverge later).

## Build

Requires: Windows x64, MSVC 14.44+, CMake 3.27+, Ninja.

```powershell
cd TriniM
cmake --preset msvc-release
cmake --build build/msvc-release
```

Outputs go to `build/<preset>/bin/`.

## Dependencies

Pulled via `FetchContent` on first configure — no vcpkg required:

| Dep | Purpose |
|---|---|
| `tomlplusplus` | TOML config parser |
| `nlohmann/json` | JSON on the wire + launcher RPC |
| `Lua 5.4` | Server-side resource VM |
| `SQLite` | Server state |
| `GameNetworkingSockets` | Transport (TCP TLS handshake + reliable streams) |
| WebView2 SDK (NuGet) | Launcher UI runtime |
