// TriniHook.dll — loaded by vodka's mod loader into the running game process.
//
// On DLL_PROCESS_ATTACH we spin up a named-pipe server that lets trinim-client.exe (the
// companion process started by the launcher) send commands into the game and observe
// results. Everything is behind one thread — we never block the game loop.

#include <windows.h>

#include "pipe_server.hpp"
#include "game_bridge.hpp"

namespace {

HANDLE g_worker_thread = nullptr;
DWORD  g_worker_tid    = 0;
volatile LONG g_shutdown = 0;

DWORD WINAPI worker(LPVOID) {
  trinim::hook::GameBridge bridge;
  bridge.initialize();  // best-effort; a missing native map is logged but non-fatal
  trinim::hook::PipeServer server;
  server.run(bridge, &g_shutdown);
  return 0;
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID /*reserved*/) {
  switch (reason) {
    case DLL_PROCESS_ATTACH:
      DisableThreadLibraryCalls(hModule);
      g_worker_thread = CreateThread(nullptr, 0, worker, nullptr, 0, &g_worker_tid);
      break;
    case DLL_PROCESS_DETACH:
      InterlockedExchange(&g_shutdown, 1);
      if (g_worker_thread) {
        WaitForSingleObject(g_worker_thread, 2000);
        CloseHandle(g_worker_thread);
        g_worker_thread = nullptr;
      }
      break;
  }
  return TRUE;
}
