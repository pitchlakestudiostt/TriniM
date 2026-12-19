# Credits

TriniM is built from scratch, but studies and adapts from a number of open-source projects.
Where we vendor a file, we keep its header. Where we adapt a technique, we name the source
here. Every entry below is at least MIT-compatible.

## Architecture inspiration

- **SixM** — the FiveM-style multiplayer platform for GTA VI whose shipped build we studied.
  No code copied; architecture decisions (launcher ↔ CLI ↔ hook ↔ server; Lua `msix.*` API;
  TOML configs; grant model; SHA-256 manifests; `host-profiles.json` matrix) follow its
  public documentation and strings.
- **FiveM / CitizenFX** — the original lineage every project in this space is downstream of.

## Game runtime

- **VODKA** (`skuza-oss/vodka`, GPL-3.0-or-later) — the Xbox Series → PC compatibility
  wrapper we target. TriniM hooks the game process started by `vodka.exe run`. Our
  integration follows vodka's documented `LARP_*` environment variables and mods folder
  convention. See `adapters/vodka/README.md` for the attach contract.
  https://github.com/skuza-oss/vodka

## Launcher (Tauri + Vite + React + Tailwind + shadcn/ui)

- **MrLightful/create-tauri-react** (MIT) — starter structure for Tauri + Vite + React + TS
  + Tailwind + shadcn. We matched layout and tool choices from this template; code written
  from scratch. https://github.com/MrLightful/create-tauri-react
- **eggfriedrice24/tauri-react-starter** (MIT) — alternate reference for Tauri+shadcn.
  https://github.com/eggfriedrice24/tauri-react-starter
- **shadcn/ui** (MIT) — the design-system HSL tokens, Button/Card/Dialog/etc. patterns.
  Components we vendor keep "Adapted from shadcn/ui" at the top. https://ui.shadcn.com
- **Radix UI** (MIT) — unstyled primitives underneath every shadcn component.
  https://www.radix-ui.com
- **Tailwind CSS** (MIT) — utility CSS. https://tailwindcss.com
- **Lucide** (ISC) — icons. https://lucide.dev
- **Framer Motion** (MIT) — animations. https://www.framer.com/motion
- **Zustand** (MIT) — client state. https://zustand.docs.pmnd.rs
- **Inter** (OFL-1.1) — UI font by Rasmus Andersson. https://rsms.me/inter
- **Tauri 2** (MIT/Apache-2.0) — the Rust desktop shell with WebView2 on Windows. Same
  stack vodka's launcher uses. https://tauri.app

## UI styling reference

- **lunar_jobscreator** — the user's own target styling. We studied the shipped `web/dist`
  bundle (shadcn tokens, Inter font, Radix usage) to calibrate visual grammar. No code
  copied.

## Directory service

- Directory service shape (POST announce / GET servers / TTL expiry / secret-gated
  mutation) follows the pattern described by a ChatGPT-produced Node.js prototype the
  user shared. Nothing from that prototype is in-tree — ours is a Rust/axum
  reimplementation.

## D3D12 render hook (TriniHook)

- **MinHook** (TsudaKageyu, BSD-2-Clause) — the detour library. Fetched via FetchContent.
  https://github.com/TsudaKageyu/minhook
- The "dummy swapchain to find `IDXGISwapChain::Present` in the vtable" pattern is public
  domain through reference implementations we studied:
  - [UniversalHookX](https://github.com/bruhmoment21/UniversalHookX) by bruhmoment21
  - [D3D12Hook](https://github.com/lxfly2000/D3D12Hook) by lxfly2000
  - [RenderHook](https://github.com/j0cb/RenderHook) by j0cb
  - [hudhook](https://docs.rs/crate/hudhook) by veeenu (Rust reference)
  - Dear ImGui's [example_win32_directx12/main.cpp](https://github.com/ocornut/imgui)
  Our `d3d_overlay.cpp` is a fresh implementation of the same technique — dummy window,
  dummy device, dummy swapchain, vtable slot 8 for Present. No code copied.

## In-game NUI components (future)

- **@nf_shadcn/ui** (MIT) — shadcn components built for FiveM NUI / CEF 103. When we land
  the CEF overlay, this is the kit to lean on. https://www.npmjs.com/package/@nf_shadcn/ui
- **9am-ui** — shadcn registry tuned for FiveM CEF. https://libraries.io/npm/9am-ui
- **ns-fivem-react-boilerplate** (MIT) — NUI-aware hooks (focus, message callbacks).
  https://npmjs.com/package/ns-fivem-react-boilerplate

## Server & client engine

- **tomlplusplus** (MIT) — TOML parser for `server.toml` / `gameplay.toml` /
  `resource.toml`. https://github.com/marzer/tomlplusplus
- **nlohmann/json** (MIT) — JSON on the wire + launcher RPC.
  https://github.com/nlohmann/json
- **Lua 5.4** (MIT) — resource VM. https://www.lua.org
- **SQLite** (public domain) — server state. https://sqlite.org
- **GameNetworkingSockets** (Valve, BSD-3-Clause) — the reliable-UDP transport used by
  SixM; we adopt the same choice. https://github.com/ValveSoftware/GameNetworkingSockets

Everything under `vendor/` keeps its upstream `LICENSE` file intact.
