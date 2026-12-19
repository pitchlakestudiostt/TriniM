# TriniM Launcher

Double-click `trinim-launcher.exe`.

The launcher window opens with the TriniM logo. First run:

1. **Installations** -> **Re-detect**. Should find `vodka-win64` in your Videos / Downloads / Desktop.
2. **Installations** -> **Pick folder...** for the Game. Point at the folder containing `game_scarlett_master.exe`.
3. **Servers** -> **Add server** with the IP of your VPS, or **Browse directory** to pull a live list from a trinim-directory service.
4. **Home** -> **Join**. Toast chain walks: Preparing -> Spawning vodka -> TriniHook attached -> Server welcome -> Session authenticated.

`TriniHook.dll` sits beside the exe so the launcher's connect flow finds it without needing extra configuration.

If the launcher reports `WebView2 runtime missing`, install the Microsoft Edge WebView2 Evergreen Runtime and relaunch.
