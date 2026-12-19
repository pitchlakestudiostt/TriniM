// TriniHook.dll — loaded by vodka's mod loader into the running game process.
//
// On DLL_PROCESS_ATTACH we start a worker thread that owns the PipeServer. On DETACH we
// call request_stop() and wait up to 2 seconds for the worker to tear down. The server
// uses overlapped I/O with a cancel event, so the wait is responsive — no indefinite
// block in ConnectNamedPipe or ReadFile.

#include <windows.h>
#include <memory>

#include "pipe_server.hpp"
#include "game_bridge.hpp"
#include "d3d_overlay.hpp"

namespace {

HANDLE g_worker_thread = nullptr;
DWORD  g_worker_tid    = 0;
std::unique_ptr<trinim::hook::PipeServer> g_server;

DWORD WINAPI worker(LPVOID) {
    trinim::hook::GameBridge bridge;
    bridge.initialize();
    // Install the D3D12 Present hook. Best-effort — if DXGI isn't loaded yet the hook
    // just won't install and the pipe side keeps working.
    trinim::hook::overlay().install(bridge);
    g_server->run(bridge);
    trinim::hook::overlay().uninstall();
    return 0;
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID /*reserved*/) {
    switch (reason) {
        case DLL_PROCESS_ATTACH:
            DisableThreadLibraryCalls(hModule);
            g_server = std::make_unique<trinim::hook::PipeServer>();
            g_worker_thread = CreateThread(nullptr, 0, worker, nullptr, 0, &g_worker_tid);
            break;
        case DLL_PROCESS_DETACH:
            if (g_server) g_server->request_stop();
            if (g_worker_thread) {
                WaitForSingleObject(g_worker_thread, 2000);
                CloseHandle(g_worker_thread);
                g_worker_thread = nullptr;
            }
            g_server.reset();
            break;
    }
    return TRUE;
}
