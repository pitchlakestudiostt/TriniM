// trinim-server: dedicated server bootstrap.
//
// Usage: trinim-server <server.toml> <gameplay.toml>
//
// This is the preflight: load configs, discover resources, cross-check declared permissions
// against the server's grants, print a readiness report. The transport, Lua VM and SQLite
// state come online in follow-up iterations.

#include "config.hpp"
#include "log.hpp"
#include "resources.hpp"

#include <protocol/permissions.hpp>

#include <filesystem>
#include <iostream>
#include <string>
#include <unordered_set>

#ifdef _WIN32
#  include <windows.h>
#endif

namespace fs = std::filesystem;

namespace {

bool launched_from_explorer() {
#ifdef _WIN32
  // Heuristic: if our console has exactly one process attached (ours), we were started by
  // explorer — pause so the user can read the message before the window closes.
  DWORD list[2] = {};
  const DWORD count = GetConsoleProcessList(list, 2);
  return count == 1;
#else
  return false;
#endif
}

void pause_for_user() {
  if (!launched_from_explorer()) return;
  std::cerr << "\nPress Enter to close this window...";
  std::cin.get();
}

int usage() {
  std::cerr <<
R"(trinim-server — dedicated multiplayer server for TriniM.

This is a CLI. The launcher spawns it with the right config files. If you want to run it
yourself, open PowerShell in the repo root and use the bundled start script:

    .\ops\Start-TriniM.ps1

Or invoke directly:

    trinim-server.exe data\server.toml data\gameplay.toml

For the launcher window with the full UI, run instead:

    cd launcher
    pnpm tauri dev
)";
  pause_for_user();
  return 2;
}

void print_banner() {
  std::cout << "----------------------------------------\n"
            << " TriniM server 0.1.0 — startup preflight \n"
            << "----------------------------------------\n";
}

bool cross_check_grants(const trinim::server::GameplayConfig& gp,
                        const std::vector<trinim::server::ResourceManifest>& resources) {
  bool ok = true;

  // Build lookups.
  std::unordered_set<std::string> resource_ids;
  for (const auto& r : resources) resource_ids.insert(r.id);

  // 1. Every grant entry must name a known resource.
  for (const auto& [resource_id, perms] : gp.grants) {
    if (!resource_ids.contains(resource_id)) {
      trinim::log::warn(std::string("grants: resource '") + resource_id + "' is unknown");
      ok = false;
    }
    for (const auto& p : perms) {
      if (!trinim::permissions::is_known(p)) {
        trinim::log::warn(std::string("grants: '") + resource_id + "' declares unknown permission '" + p + "'");
        ok = false;
      }
    }
  }

  // 2. Every declared permission on a resource must either be granted or be ungranted and the
  //    resource told accordingly at load time. For now, emit a hint when a declared permission
  //    is missing from the server's grant map.
  for (const auto& r : resources) {
    const auto it = gp.grants.find(r.id);
    const auto* granted = (it == gp.grants.end()) ? nullptr : &it->second;
    for (const auto& p : r.declared_permissions) {
      if (!trinim::permissions::is_known(p)) {
        trinim::log::warn(std::string("resource '") + r.id + "' declares unknown permission '" + p + "'");
        ok = false;
        continue;
      }
      if (!granted ||
          std::find(granted->begin(), granted->end(), p) == granted->end()) {
        trinim::log::info(std::string("resource '") + r.id + "' declares '" + p + "' but server has not granted it (call will fail with not_allowed)");
      }
    }
  }

  return ok;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return usage();

  struct PauseGuard {
    ~PauseGuard() { pause_for_user(); }
  } pause_guard;


  const fs::path server_toml  = argv[1];
  const fs::path gameplay_toml = argv[2];

  trinim::server::ServerConfig server;
  trinim::server::GameplayConfig gameplay;
  try {
    server   = trinim::server::load_server_config(server_toml);
    gameplay = trinim::server::load_gameplay_config(gameplay_toml);
  } catch (const std::exception& e) {
    trinim::log::error_(std::string("config load failed: ") + e.what());
    return 1;
  }

  if (server.id != gameplay.server_id) {
    trinim::log::error_(std::string("server.id='") + server.id +
                        "' does not match gameplay.server_id='" + gameplay.server_id + "'");
    return 1;
  }

  print_banner();
  trinim::log::info(std::string("server: ") + server.name + " (" + server.id + ")");
  trinim::log::info(std::string("listen: ") + server.network_address + ":" + std::to_string(server.network_port));
  trinim::log::info(std::string("state : ") + server.state_directory.string());
  trinim::log::info(std::string("db    : ") + gameplay.database.string());
  trinim::log::info(std::string("auth  : ") + gameplay.authentication +
                    (gameplay.auth_issuer.empty() ? "" : std::string(" (") + gameplay.auth_issuer + ")"));
  trinim::log::info(std::string("ui    : profile=") + gameplay.ui_profile);

  // Resources
  const fs::path base = gameplay_toml.parent_path();
  const fs::path resources_dir =
      gameplay.resources_dir.is_absolute() ? gameplay.resources_dir : (base.parent_path() / gameplay.resources_dir);
  const auto resources = trinim::server::discover_resources(resources_dir);

  trinim::log::info(std::string("resources at ") + resources_dir.string() +
                    ": " + std::to_string(resources.size()) + " found");
  for (const auto& r : resources) {
    std::string perms;
    for (const auto& p : r.declared_permissions) {
      if (!perms.empty()) perms += ",";
      perms += p;
    }
    trinim::log::info("  - " + r.id + "  v" + r.version +
                      "  scripts=[" + (r.scripts.empty() ? "" : r.scripts.front()) +
                      (r.scripts.size() > 1 ? ",...]" : "]") +
                      "  perms=[" + perms + "]");
  }

  const bool grants_ok = cross_check_grants(gameplay, resources);
  if (!grants_ok) {
    trinim::log::error_("grants cross-check failed; fix gameplay.toml [grants] and restart");
    return 1;
  }

  trinim::log::info("preflight OK — transport/Lua/SQLite come online in the next iteration");
  return 0;
}
