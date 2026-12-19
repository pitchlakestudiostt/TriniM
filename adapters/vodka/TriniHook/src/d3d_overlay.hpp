// D3D12 Present hook for TriniHook.
//
// Part 1 of the in-game overlay: find IDXGISwapChain::Present in the game's vtable via
// the standard dummy-swapchain technique, detour it with MinHook, and count frames so
// the companion can prove we're inside the render loop. Part 2 wires ImGui and the
// logo texture.
//
// Adapted from the publicly documented pattern used by:
//   * UniversalHookX  (bruhmoment21)   https://github.com/bruhmoment21/UniversalHookX
//   * D3D12Hook       (lxfly2000)      https://github.com/lxfly2000/D3D12Hook
//   * hudhook         (veeenu, Rust)   https://docs.rs/crate/hudhook
//   * Dear ImGui's    example_win32_directx12/main.cpp
#pragma once

#include <cstdint>

namespace trinim::hook {

class GameBridge;

class D3DOverlay {
public:
    // Installs the Present detour. Must be called once from the worker thread. `bridge`
    // receives on_frame() every time the game presents, so game.d3d_info returns a live
    // counter you can poll from the companion client.
    bool install(GameBridge& bridge);

    // Uninstalls the detour. Safe to call from DLL_PROCESS_DETACH.
    void uninstall();

    bool installed() const { return installed_; }
    std::uint64_t frames_presented() const { return frames_; }

private:
    bool          installed_ = false;
    std::uint64_t frames_    = 0;
};

// Singleton accessor — the Present detour needs to find the overlay without capturing
// state (it's a C function pointer).
D3DOverlay& overlay();

}  // namespace trinim::hook
