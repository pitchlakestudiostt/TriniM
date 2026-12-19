# adapters/vodka — hook DLL for the vodka-win64 runtime

Dropping `TriniHook.dll` into `<vodka>\mods\` lets vodka's own mod loader attach us into the
running game process. From there we open a named pipe and let `trinim-client.exe` drive us
from the launcher.

## The attach contract

1. User installs vodka (per its README) into any folder containing `vodka.exe`.
2. The launcher's `launcher.connect` copies `TriniHook.dll` into `<vodka>\mods\` right
   before spawning the game.
3. Vodka's loader `LoadLibrary`s every `.dll` and `.asi` in `mods\`.
4. `DllMain(DLL_PROCESS_ATTACH)` runs inside the game process. We immediately create
   `\\.\pipe\trinim-hook.<pid>` and spawn a worker thread that waits for `trinim-client.exe`.
5. `trinim-client.exe --larp-pid <PID>` connects to that pipe and starts exchanging the
   observation / command messages documented in `shared/protocol/messages.hpp`.

## Why a pipe

Named pipes on Windows are the shortest-latency IPC that works without a kernel driver and
survives process reboots on either side. Shared memory + manual signaling (SixM's
observation_channel) is faster for high-rate pose streams; a pipe is plenty for the join
handshake. The pose channel upgrades to shared memory once the server tick loop is wired.

## Build

```powershell
.\ops\Build.ps1 -Preset msvc-release
```

Output: `build\msvc-release\bin\TriniHook.dll`

## License

The hook DLL is part of TriniM and licensed with the rest of the repo. It never ships game
files; it only runs inside a game you already own. See the top-level `LICENSE` and
`CREDITS.md`.
