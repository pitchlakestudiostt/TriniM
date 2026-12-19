# Status — what works, what doesn't, what's next

Last updated: 2026-12-19

This doc is the honest state of the platform versus the end-user experience. If something
in the launcher UI reads "ready" but you tried it and it didn't do what the toast said,
look here first.

## Works end-to-end

- **Server**: `trinim-server.exe +exec server.cfg` loads 21 component DLLs in order,
  binds TCP endpoint(s), accepts connections, runs the welcome / session.authenticated /
  broadcast dispatch. Verified with real multi-client connect.
- **Client (TCP side)**: `trinim-client.exe --adapter larp --transport tcp <addr>`
  connects, authenticates, pings every 5 s, pumps server events to stdout as JSON.
- **Launcher directory browse**: `launcher.probe_server` + `launcher.add_server` +
  `launcher.directory_fetch` all exercised against real running services.
- **Directory service**: `trinim-directory.exe` accepts announcements, expires after 90 s,
  serves the public list.
- **Vodka detection and launch**: the launcher finds `vodka-win64` in the common
  locations, verifies vodka.exe is a real PE32+, drops TriniHook.dll into
  `<vodka>\mods\`, and spawns `vodka.exe run <game> --execute --console series-s`.
  That part works.
- **TriniHook attach**: the DLL loads inside the vodka-started game process,
  `GameBridge::initialize` enumerates every loaded module, exposes `game.info` returning
  pid, exe path, host module, module list. The companion client opens the pipe and
  surfaces this to the UI.

## Partial — attached but passive

- **TriniHook in-game render**: the hook is in the process but currently has **no**
  presence on screen. The named pipe serves, modules are enumerated, but nothing is
  drawn in-game. A D3D12 Present hook (part 1 lands with this commit) is the first step
  toward a logo / HUD / scaled UI overlay.

## Does not work yet

- **Logo overlay at top centre of the player screen.** The `trinim.brand` server
  resource is written in the FiveM NUI dialect (`SendNuiMessage`, `SetNuiFocus`,
  `RegisterNuiCallback`). Those APIs are only available when a CEF browser runs inside
  the game and a Lua VM has registered the NUI bindings. We have neither.
  - For the resource shape to actually run, we need **either** a CEF overlay
    (SixM's `ui_host\msix_cef_ui_host.exe`-style out-of-process browser composited onto
    the game's swap chain), **or** a direct render overlay via our own D3D12 Present hook
    + ImGui + a texture loader for the logo image.
  - Short-term workaround that gets you something on screen: the D3D12 Present hook
    plus an ImGui draw call. That's part 2 of the overlay work and doesn't touch the
    `trinim.brand` server resource at all.

- **Freeroam spawn.** Right now the launcher spawns vodka which boots the Xbox Series
  title into its own main menu. The game drops you into story mode because nothing is
  overriding its mission loader.
  - To put every joining player in freeroam we need the game's script-native dispatch
    bound to actual function pointers at specific offsets in the Xbox Series binary
    (the pattern SixM's own `ViceHook` implements for GTA VI). This is reverse-engineering
    work on the game binary; no public map of those offsets exists yet for the Scarlett
    build.
  - Interim option: version-specific byte patches to short-circuit the story intro. This
    is fragile and breaks every time the user updates the game.

- **Lua resource execution.** `trinim.scripting.core` and `trinim.scripting.lua` ship as
  stub components. The server discovers resources and reads their `fxmanifest.lua`, but
  nothing actually runs their `server_script` Lua code — there's no Lua VM registered
  in the server process. Grants, event bus, `trinim.on` / `trinim.emit` all land once
  the Lua VM components become real.

## Next passes in priority order

1. **D3D12 Present hook (part 1)** — prove we're in the render loop. Just count frames.
   LANDING NOW.
2. **ImGui + logo render (part 2)** — load the logo PNG from
   `<vodka>\mods\trinim-brand\logo.png`, draw a quad at the top centre every Present.
3. **Lua VM in `trinim.scripting.lua`** — embed Lua 5.4, bind `trinim.*`, run the
   server-side resources we already discover.
4. **Game native dispatch** — the long one. Pattern-scan the Xbox Series binary for the
   script-native dispatcher, invoke natives by hash.
5. **Freeroam spawn** — once natives work, wire up `NETWORK_SESSION_HOST` /
   `NETWORK_ADD_FRIEND_FROM_MENU` / the spawn-point writers.

## Community references we're adapting

- [UniversalHookX](https://github.com/bruhmoment21/UniversalHookX) — dummy-swapchain
  pattern for finding `IDXGISwapChain::Present` without touching the running game
- [lxfly2000/D3D12Hook](https://github.com/lxfly2000/D3D12Hook) — minimal D3D12 hook
  with on-screen text
- [j0cb/RenderHook](https://github.com/j0cb/RenderHook) — multi-API hook structure
- [hudhook](https://docs.rs/crate/hudhook/0.9.0) — Rust production implementation
- [MinHook](https://github.com/TsudaKageyu/minhook) — the detour library we use
- Dear ImGui's [imgui_impl_dx12.cpp](https://github.com/ocornut/imgui) — the DX12
  backend reference
- FiveM docs for `NetworkIsSessionStarted`, `playerSpawned`, spawnmanager — the spawn
  readiness pattern we'll mirror once natives are bound

Credits for each adapted pattern go into `CREDITS.md` as they land in code.
