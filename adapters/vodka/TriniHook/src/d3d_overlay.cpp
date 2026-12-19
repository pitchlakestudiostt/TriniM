#include "d3d_overlay.hpp"
#include "game_bridge.hpp"

#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <atomic>

#include <MinHook.h>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

namespace trinim::hook {

namespace {

using PresentFn = HRESULT (WINAPI*)(IDXGISwapChain3*, UINT, UINT);

PresentFn                     g_original_present = nullptr;
std::atomic<GameBridge*>      g_bridge          { nullptr };
std::atomic<std::uint64_t>    g_frame_counter   { 0 };

HRESULT WINAPI hooked_present(IDXGISwapChain3* swap, UINT sync, UINT flags) {
    g_frame_counter.fetch_add(1, std::memory_order_relaxed);
    if (auto* b = g_bridge.load(std::memory_order_relaxed)) b->on_frame();
    // Part 2: ImGui_ImplDX12_NewFrame + draw logo here.
    return g_original_present(swap, sync, flags);
}

// Creates a hidden window, a D3D12 device, a swapchain bound to that window, and
// reads the Present pointer from its vtable. Everything is released before we return.
// The pointer we returned is an offset into a real DXGI object's vtable so it stays
// valid for the lifetime of the DLL in the process.
PresentFn find_present_in_vtable() {
    WNDCLASSEX wc{ sizeof(wc) };
    wc.lpfnWndProc   = DefWindowProcA;
    wc.hInstance     = ::GetModuleHandle(nullptr);
    wc.lpszClassName = "trinim_dummy_swap";
    ::RegisterClassEx(&wc);
    HWND hwnd = ::CreateWindowA(wc.lpszClassName, "trinim", WS_OVERLAPPEDWINDOW,
                                0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) return nullptr;

    IDXGIFactory4* factory = nullptr;
    if (FAILED(::CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) { ::DestroyWindow(hwnd); return nullptr; }
    ID3D12Device* device = nullptr;
    HRESULT hr = ::D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device));
    if (FAILED(hr)) {
        factory->Release(); ::DestroyWindow(hwnd); return nullptr;
    }

    D3D12_COMMAND_QUEUE_DESC qdesc{};
    qdesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ID3D12CommandQueue* queue = nullptr;
    if (FAILED(device->CreateCommandQueue(&qdesc, IID_PPV_ARGS(&queue)))) {
        device->Release(); factory->Release(); ::DestroyWindow(hwnd); return nullptr;
    }

    DXGI_SWAP_CHAIN_DESC1 sdesc{};
    sdesc.Format      = DXGI_FORMAT_R8G8B8A8_UNORM;
    sdesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sdesc.BufferCount = 2;
    sdesc.Width       = 100;
    sdesc.Height      = 100;
    sdesc.SampleDesc.Count = 1;
    sdesc.SwapEffect  = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    IDXGISwapChain1* swap1 = nullptr;
    PresentFn present = nullptr;
    if (SUCCEEDED(factory->CreateSwapChainForHwnd(queue, hwnd, &sdesc, nullptr, nullptr, &swap1))) {
        // Present is at vtable slot 8 on IDXGISwapChain / IDXGISwapChain3.
        void** vtable = *reinterpret_cast<void***>(swap1);
        present = reinterpret_cast<PresentFn>(vtable[8]);
        swap1->Release();
    }

    queue->Release();
    device->Release();
    factory->Release();
    ::DestroyWindow(hwnd);
    ::UnregisterClassA(wc.lpszClassName, wc.hInstance);
    return present;
}

}  // namespace

D3DOverlay& overlay() {
    static D3DOverlay instance;
    return instance;
}

bool D3DOverlay::install(GameBridge& bridge) {
    if (installed_) return true;
    if (MH_Initialize() != MH_OK && MH_Initialize() != MH_ERROR_ALREADY_INITIALIZED) return false;

    PresentFn target = find_present_in_vtable();
    if (!target) return false;

    g_bridge.store(&bridge, std::memory_order_release);
    void* orig_raw = nullptr;
    if (MH_CreateHook(reinterpret_cast<LPVOID>(target),
                      reinterpret_cast<LPVOID>(&hooked_present),
                      &orig_raw) != MH_OK) return false;
    g_original_present = reinterpret_cast<PresentFn>(orig_raw);
    if (MH_EnableHook(reinterpret_cast<LPVOID>(target)) != MH_OK) return false;

    installed_ = true;
    return true;
}

void D3DOverlay::uninstall() {
    if (!installed_) return;
    MH_DisableHook(MH_ALL_HOOKS);
    MH_Uninitialize();
    g_bridge.store(nullptr, std::memory_order_release);
    installed_ = false;
}

}  // namespace trinim::hook
