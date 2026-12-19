#pragma once

#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace trinim::server {

struct ServerConfig {
  std::string id;
  std::string name;
  std::string description;
  int max_players = 8;
  std::filesystem::path state_directory = "state";
  bool autostart_resources = true;

  std::string network_address = "127.0.0.1";
  int network_port = 30120;

  bool access_allowlist = false;
  bool access_maintenance = false;

  std::string log_level = "info";
  std::filesystem::path log_directory = "logs";

  bool management_api_enabled = false;
};

struct GameplayConfig {
  std::string server_id;
  std::filesystem::path database = "state/gameplay.db";
  std::filesystem::path resources_dir = "resources";
  std::string authentication = "dev";
  bool require_character_to_move = true;
  int max_characters = 2;
  std::string duplicate_login = "reject";
  std::filesystem::path appearance_file;

  std::string auth_issuer;

  std::string listing_region;
  std::string listing_mode;
  std::vector<std::string> listing_tags;
  std::string listing_visibility;

  int cmd_per_second = 5;
  int cmd_burst = 10;
  int login_attempts = 3;

  std::vector<std::string> player_commands_allowed;
  std::vector<std::string> player_commands_no_session;

  // resource id -> granted permissions
  std::unordered_map<std::string, std::vector<std::string>> grants;

  std::string ui_profile = "freeroam";
  std::vector<std::string> ui_resources;
  std::vector<std::string> ui_hud_modules;

  int world_start_hour = 12;
  int world_start_minute = 0;
  double world_time_scale = 1.0;
};

ServerConfig load_server_config(const std::filesystem::path& path);
GameplayConfig load_gameplay_config(const std::filesystem::path& path);

}  // namespace trinim::server
