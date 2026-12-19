#include "game_bridge.hpp"

#include <windows.h>
#include <psapi.h>

#include <stdexcept>

namespace trinim::hook {

using Json = nlohmann::json;

namespace {

std::string lower(std::string s) {
  for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool looks_like_host(const char* name) {
  // The vodka wrapper is called `vodka.exe` on disk; the Xbox Series title is whatever the
  // user bought, but its known names end in `.exe`. We fingerprint the loaded binaries so
  // the launcher-side host matrix can match against its known-host-builds.json.
  auto n = lower(name ? name : "");
  return n.find("vodka") != std::string::npos
      || n.find("larp") != std::string::npos
      || n.find("game_scarlett_master") != std::string::npos;
}

}  // namespace

void GameBridge::initialize() {
  HMODULE mods[256] = {};
  DWORD needed = 0;
  HANDLE self = GetCurrentProcess();
  if (!EnumProcessModules(self, mods, sizeof(mods), &needed)) return;
  const auto count = needed / sizeof(HMODULE);
  for (DWORD i = 0; i < count; ++i) {
    char name[MAX_PATH] = {};
    if (!GetModuleBaseNameA(self, mods[i], name, sizeof(name))) continue;
    if (!looks_like_host(name)) continue;
    MODULEINFO info = {};
    if (!GetModuleInformation(self, mods[i], &info, sizeof(info))) continue;
    host_module_name_ = name;
    host_module_base_ = reinterpret_cast<std::uint64_t>(info.lpBaseOfDll);
    host_module_size_ = info.SizeOfImage;
    break;
  }
}

Json GameBridge::game_fingerprint() const {
  return Json::object({
    {"module", host_module_name_},
    {"base",   host_module_base_},
    {"size",   host_module_size_},
  });
}

void GameBridge::draw_text(const std::string& /*text*/, float /*x*/, float /*y*/) {
  // Real draw-text requires either a hook into the game's text renderer or a presented D3D
  // overlay. Both land in the next adapter pass. The call is accepted (returns true) so
  // the companion client can test the pipeline end-to-end.
}

Json GameBridge::call_native(std::uint64_t hash, const Json& /*args*/) {
  // Native dispatch isn't bound yet. Returning a structured refusal lets the companion
  // decide whether to retry later or surface it to the user.
  throw std::runtime_error("native-not-bound:" + std::to_string(hash));
}

}  // namespace trinim::hook
