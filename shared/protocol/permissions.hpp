// Declared grants a resource can request in its resource.toml, and the server enforces at
// every trinim.* API call. Same model as SixM: grant strings on both sides; a call fails
// with "not_allowed:<grant>" when the resource lacks it.
#pragma once

#include <string_view>
#include <array>

namespace trinim::permissions {

inline constexpr std::string_view kSessionsRead     = "sessions.read";
inline constexpr std::string_view kSessionsManage   = "sessions.manage";

inline constexpr std::string_view kCharactersRead   = "characters.read";
inline constexpr std::string_view kCharactersManage = "characters.manage";
inline constexpr std::string_view kCharactersData   = "characters.data";

inline constexpr std::string_view kWorldRead        = "world.read";
inline constexpr std::string_view kWorldManage      = "world.manage";

inline constexpr std::string_view kVitalsManage     = "vitals.manage";
inline constexpr std::string_view kEconomyRead      = "economy.read";
inline constexpr std::string_view kEconomyWrite     = "economy.write";

inline constexpr std::string_view kVehiclesRead     = "vehicles.read";
inline constexpr std::string_view kVehiclesManage   = "vehicles.manage";

inline constexpr std::string_view kCommandsRegister = "commands.register";
inline constexpr std::string_view kHttpRequest      = "http.request";

inline constexpr std::string_view kUiSend           = "trinim.ui.send";
inline constexpr std::string_view kPlayersStatus    = "trinim.players.status";
inline constexpr std::string_view kOnlinePolicy     = "trinim.online.policy";

inline constexpr std::array<std::string_view, 17> kAll = {
  kSessionsRead, kSessionsManage,
  kCharactersRead, kCharactersManage, kCharactersData,
  kWorldRead, kWorldManage,
  kVitalsManage,
  kEconomyRead, kEconomyWrite,
  kVehiclesRead, kVehiclesManage,
  kCommandsRegister, kHttpRequest,
  kUiSend, kPlayersStatus, kOnlinePolicy,
};

constexpr bool is_known(std::string_view s) {
  for (const auto& p : kAll) if (p == s) return true;
  return false;
}

}  // namespace trinim::permissions
