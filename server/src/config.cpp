#include "config.hpp"

#include <toml++/toml.h>
#include <stdexcept>
#include <sstream>

namespace fs = std::filesystem;

namespace trinim::server {

namespace {

template <typename T>
T must(const toml::table& t, const char* section, const char* key) {
  const auto* sect = t.get_as<toml::table>(section);
  if (!sect) throw std::runtime_error(std::string("missing [") + section + "]");
  auto v = sect->get(key);
  if (!v) throw std::runtime_error(std::string("missing [") + section + "]." + key);
  if (auto conv = v->template value<T>()) return *conv;
  throw std::runtime_error(std::string("wrong type: [") + section + "]." + key);
}

template <typename T>
T opt(const toml::table& t, const char* section, const char* key, T fallback) {
  const auto* sect = t.get_as<toml::table>(section);
  if (!sect) return fallback;
  auto v = sect->get(key);
  if (!v) return fallback;
  if (auto conv = v->template value<T>()) return *conv;
  return fallback;
}

// Signed integer widths narrower than int64_t: TOML stores all integers as int64, so we
// fetch that and narrow explicitly. Avoids C4244 under /WX while keeping the call sites
// natural.
template <typename Target>
Target opt_i(const toml::table& t, const char* section, const char* key, Target fallback) {
  const auto* sect = t.get_as<toml::table>(section);
  if (!sect) return fallback;
  auto v = sect->get(key);
  if (!v) return fallback;
  if (auto conv = v->template value<int64_t>()) return static_cast<Target>(*conv);
  return fallback;
}

std::vector<std::string> opt_array(const toml::table& t, const char* section, const char* key) {
  std::vector<std::string> out;
  const auto* sect = t.get_as<toml::table>(section);
  if (!sect) return out;
  const auto* arr = sect->get_as<toml::array>(key);
  if (!arr) return out;
  for (const auto& elem : *arr) {
    if (auto s = elem.value<std::string>()) out.push_back(*s);
  }
  return out;
}

}  // namespace

ServerConfig load_server_config(const fs::path& path) {
  toml::table t = toml::parse_file(path.string());
  ServerConfig c;
  c.id               = must<std::string>(t, "server", "id");
  c.name             = must<std::string>(t, "server", "name");
  c.description      = opt<std::string>(t, "server", "description", "");
  c.max_players      = opt_i<int>(t, "server", "max_players", 8);
  c.state_directory  = opt<std::string>(t, "server", "state_directory", "state");
  c.autostart_resources = opt<bool>(t, "server", "autostart_resources", true);

  c.network_address  = opt<std::string>(t, "network", "address", "127.0.0.1");
  c.network_port     = opt_i<int>(t, "network", "port", 30120);

  c.access_allowlist = opt<bool>(t, "access", "allowlist", false);
  c.access_maintenance = opt<bool>(t, "access", "maintenance", false);

  c.log_level = opt<std::string>(t, "logging", "level", "info");
  c.log_directory = opt<std::string>(t, "logging", "directory", "logs");

  c.management_api_enabled = opt<bool>(t, "management_api", "enabled", false);
  return c;
}

GameplayConfig load_gameplay_config(const fs::path& path) {
  toml::table t = toml::parse_file(path.string());
  GameplayConfig c;
  c.server_id       = must<std::string>(t, "gameplay", "server_id");
  c.database        = opt<std::string>(t, "gameplay", "database", "state/gameplay.db");
  c.resources_dir   = opt<std::string>(t, "gameplay", "resources", "resources");
  c.authentication  = opt<std::string>(t, "gameplay", "authentication", "dev");
  c.require_character_to_move = opt<bool>(t, "gameplay", "require_character_to_move", true);
  c.max_characters  = opt_i<int>(t, "gameplay", "max_characters", 2);
  c.duplicate_login = opt<std::string>(t, "gameplay", "duplicate_login", "reject");
  c.appearance_file = opt<std::string>(t, "gameplay", "appearance_file", "");

  c.auth_issuer = opt<std::string>(t, "auth", "issuer", "");

  c.listing_region     = opt<std::string>(t, "listing", "region", "local");
  c.listing_mode       = opt<std::string>(t, "listing", "mode", "freeroam");
  c.listing_tags       = opt_array(t, "listing", "tags");
  c.listing_visibility = opt<std::string>(t, "listing", "visibility", "private");

  c.cmd_per_second  = opt_i<int>(t, "limits", "commands_per_second", 5);
  c.cmd_burst       = opt_i<int>(t, "limits", "command_burst", 10);
  c.login_attempts  = opt_i<int>(t, "limits", "login_attempts", 3);

  c.player_commands_allowed    = opt_array(t, "player_commands", "allowed");
  c.player_commands_no_session = opt_array(t, "player_commands", "no_session");

  if (const auto* grants = t.get_as<toml::table>("grants")) {
    for (const auto& [resource_id, node] : *grants) {
      if (const auto* arr = node.as_array()) {
        std::vector<std::string> perms;
        for (const auto& elem : *arr) {
          if (auto s = elem.value<std::string>()) perms.push_back(*s);
        }
        c.grants.emplace(std::string(resource_id.str()), std::move(perms));
      }
    }
  }

  c.ui_profile      = opt<std::string>(t, "ui", "profile", "freeroam");
  c.ui_resources    = opt_array(t, "ui", "resources");
  c.ui_hud_modules  = opt_array(t, "ui", "hud_modules");

  c.world_start_hour   = opt_i<int>(t, "world", "start_hour", 12);
  c.world_start_minute = opt_i<int>(t, "world", "start_minute", 0);
  c.world_time_scale   = opt<double>(t, "world", "time_scale", 1.0);

  return c;
}

}  // namespace trinim::server
