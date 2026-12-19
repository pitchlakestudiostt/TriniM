// GameBridge — what TriniHook.dll can tell the companion about the host process it's
// loaded into. Lives behind the pipe_server dispatch.
#pragma once

#include <nlohmann/json.hpp>

#include <atomic>
#include <string>
#include <vector>

namespace trinim::hook {

struct ModuleEntry {
    std::string   name;
    std::uint64_t base = 0;
    std::uint64_t size = 0;
    std::string   full_path;
};

class GameBridge {
public:
    void initialize();

    // Compact identification used in the hook.hello frame.
    nlohmann::json game_fingerprint() const;

    // Fuller diagnostics for `game.info`. Enumerates loaded modules so the launcher UI
    // can show "yes — your hook is really running inside vodka.exe".
    nlohmann::json game_info() const;

    // Per-API hook status: whether the D3D12 Present detour is live and its frame tally.
    nlohmann::json d3d_info() const;

    std::uint64_t frame_counter() const { return frame_.load(std::memory_order_relaxed); }
    void          on_frame() { frame_.fetch_add(1, std::memory_order_relaxed); }

    void          draw_text(const std::string& text, float x, float y);
    nlohmann::json call_native(std::uint64_t hash, const nlohmann::json& args);

private:
    std::atomic<std::uint64_t> frame_ { 0 };
    std::string   exe_path_;
    std::string   host_module_name_;
    std::uint64_t host_module_base_ { 0 };
    std::uint64_t host_module_size_ { 0 };
    std::vector<ModuleEntry> modules_;
};

}  // namespace trinim::hook
