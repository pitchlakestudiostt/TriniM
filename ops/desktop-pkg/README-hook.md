# TriniHook.dll

In-process extension loaded by vodka's mod loader. The launcher copies it into `<vodka>\mods\TriniHook.dll` right before spawning the game, so you usually don't touch it.

## Manual install

If you want to run vodka without the launcher:

1. Copy `TriniHook.dll` into `<your vodka-win64 folder>\mods\`.
2. Start the game through vodka as usual.
3. In another window, run `trinim-client.exe --adapter larp --larp-pid <PID>` with the vodka process's PID.

The hook opens `\\.\pipe\trinim-hook.<pid>`. The companion client opens the pipe and pumps `game.info`, `ping` and `hook.hello` records back out. See the `game.info` response for the fingerprint evidence (exe path, loaded modules, host module base/size).
