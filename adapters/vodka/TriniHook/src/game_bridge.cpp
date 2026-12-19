#include "game_bridge.hpp"
#include "d3d_overlay.hpp"

#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <stdexcept>

namespace trinim::hook {

using Json = nlohmann::json;

namespace {

std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool looks_like_host(const std::string& lname) {
    return lname.find("vodka") != std::string::npos
        || lname.find("larp")  != std::string::npos
        || lname.find("game_scarlett_master") != std::string::npos;
}

std::string current_exe_path() {
    char buf[MAX_PATH] = {};
    const DWORD n = ::GetModuleFileNameA(nullptr, buf, MAX_PATH);
    return (n > 0) ? std::string(buf, buf + n) : std::string{};
}

}  // namespace

void GameBridge::initialize() {
    exe_path_ = current_exe_path();

    HMODULE mods[512] = {};
    DWORD needed = 0;
    HANDLE self = ::GetCurrentProcess();
    if (!::EnumProcessModules(self, mods, sizeof(mods), &needed)) return;
    const auto count = needed / sizeof(HMODULE);

    for (DWORD i = 0; i < count; ++i) {
        char base[MAX_PATH] = {};
        char full[MAX_PATH] = {};
        if (!::GetModuleBaseNameA(self, mods[i], base, sizeof(base))) continue;
        ::GetModuleFileNameExA(self, mods[i], full, sizeof(full));
        MODULEINFO info = {};
        if (!::GetModuleInformation(self, mods[i], &info, sizeof(info))) continue;

        ModuleEntry e;
        e.name      = base;
        e.full_path = full;
        e.base      = reinterpret_cast<std::uint64_t>(info.lpBaseOfDll);
        e.size      = info.SizeOfImage;
        modules_.push_back(std::move(e));

        if (host_module_name_.empty() && looks_like_host(lower(base))) {
            host_module_name_ = base;
            host_module_base_ = reinterpret_cast<std::uint64_t>(info.lpBaseOfDll);
            host_module_size_ = info.SizeOfImage;
        }
    }

    // Deterministic ordering for diagnostics.
    std::sort(modules_.begin(), modules_.end(),
              [](const ModuleEntry& a, const ModuleEntry& b) { return a.name < b.name; });
}

Json GameBridge::game_fingerprint() const {
    return Json::object({
        {"module", host_module_name_},
        {"base",   host_module_base_},
        {"size",   host_module_size_},
        {"exe",    exe_path_},
    });
}

Json GameBridge::game_info() const {
    Json modules = Json::array();
    for (const auto& m : modules_) {
        modules.push_back(Json::object({
            {"name", m.name},
            {"base", m.base},
            {"size", m.size},
            {"path", m.full_path},
        }));
    }
    return Json::object({
        {"pid",    static_cast<unsigned long>(::GetCurrentProcessId())},
        {"exe",    exe_path_},
        {"host",   Json::object({
            {"module", host_module_name_},
            {"base",   host_module_base_},
            {"size",   host_module_size_},
        })},
        {"frame",   frame_.load(std::memory_order_relaxed)},
        {"modules", modules},
    });
}

Json GameBridge::d3d_info() const {
    auto& o = overlay();
    return Json::object({
        {"present_hook_installed", o.installed()},
        {"frames_presented",       o.frames_presented()},
    });
}

void GameBridge::draw_text(const std::string&, float, float) {
    // Draw-text is a game-side render hook. Needs a D3D11/12 present hook before the
    // right overlay implementation can live here. The call is accepted (returns success)
    // so the pipeline can be exercised end-to-end today.
}

Json GameBridge::call_native(std::uint64_t hash, const Json& /*args*/) {
    throw std::runtime_error("native-not-bound:" + std::to_string(hash));
}

}  // namespace trinim::hook
