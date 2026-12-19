# Contributing to TriniM

Thanks for wanting to help. TriniM is a FiveM-style multiplayer platform targeting the
Xbox Series GTA VI build via [vodka](https://github.com/skuza-oss/vodka). This document
covers how we work.

## Scope

TriniM is three executables and one DLL:

- `trinim-server.exe` — dedicated server, Lua resource host
- `trinim-client.exe` — one process per Join, driver for the game hook
- `trinim-launcher.exe` — Tauri + React UI
- `TriniHook.dll` — in-process extension loaded by vodka's mod loader

The architecture is documented in `sixm_analysis/notes/ARCHITECTURE_AND_CLONE_PLAN.md`
(our reverse-engineering notes on the SixM reference) and the top-level `README.md`.

## Prerequisites

| Tool | Version | Purpose |
|---|---|---|
| Visual Studio 2022 Build Tools | 17.x | MSVC `cl.exe` for both C++ and Rust MSVC |
| CMake | 3.27+ | C++ build |
| Ninja | any recent | CMake generator |
| Node.js | 20+ | launcher frontend |
| pnpm | 11+ (npm 10+ works) | launcher deps |
| Rust (rustup) | stable | Tauri backend |
| PowerShell | 5.1+ | ops scripts |

Install in one go with winget:

```powershell
winget install --exact --id Kitware.CMake
winget install --exact --id Ninja-build.Ninja
winget install --exact --id OpenJS.NodeJS.LTS
winget install --exact --id pnpm.pnpm
winget install --exact --id Rustlang.Rustup
```

Visual Studio Build Tools must be installed separately with the C++ workload.

## Build everything

```powershell
# native (server, client, TriniHook.dll)
.\ops\Build.ps1 -Preset msvc-release

# launcher window (dev mode, hot reload)
.\ops\Run-Launcher.ps1

# launcher release exe (no installer)
.\ops\Run-Launcher.ps1 -Exe

# launcher release exe + MSI/NSIS installers
.\ops\Run-Launcher.ps1 -Build
```

Build output:

- `build/msvc-release/bin/{trinim-server,trinim-client,TriniHook}.{exe,dll}`
- `launcher/src-tauri/target/release/trinim-launcher.exe`

## Layout

```
client/             trinim-client.exe source (C++ 20)
server/             trinim-server.exe source (C++ 20)
shared/protocol/    cross-cutting message / permission headers
adapters/vodka/     game-adapter package (TriniHook/ etc.)
resources/          Lua reference resources (trinim.characters, trinim.lifecycle, ...)
data/               default server.toml + gameplay.toml + runtime-capabilities.json
hosts/              host-profiles.json + per-build SHA-256 matrices
launcher/           Tauri + Vite + React + Tailwind + shadcn UI
ops/                PowerShell driver scripts
tools/              dev-time helpers (manifest generator, etc.)
docs/               developer-facing specs
```

## Coding rules

- C++: `/W4 /WX` clean, C++20 features OK, no exceptions across module boundaries,
  `noexcept` where it can hold.
- Rust: `cargo clippy --all-targets -- -D warnings` clean before PR.
- TypeScript: `tsc -b` clean, no `any` without a comment.
- CSS: Tailwind classes; new design tokens go in `launcher/src/styles/globals.css`,
  mirroring the shadcn/ui token shape we inherit from lunar_jobscreator.
- Lua resources: declare every permission in `resource.toml`; the server will refuse
  granted-but-undeclared calls.

## Commit style

Short imperative subject, scope first:

```
server: add grant cross-check at startup
launcher: wire sonner toasts to backend progress stream
hook: open \\.\pipe\trinim-hook.<pid> on PROCESS_ATTACH
```

Reference the issue or PR number in the body, not the subject.

## PRs

- Small and focused. If you want to land a 1500-line patch, open a tracking issue first
  so we can agree on the shape.
- Keep unrelated changes out — a reformat is its own PR.
- The CI workflow runs `tsc -b`, `vite build`, `cargo check`, and the C++ build. All
  three must be green.

## Security

Report vulnerabilities privately via `SECURITY.md`. Please do not file public issues for
anything that reveals a working attack against a server operator.

## License

MIT — see `LICENSE`. By contributing you agree your contribution is MIT-licensed too.
Third-party code we vendor keeps its upstream licence; see `CREDITS.md` for the list.
