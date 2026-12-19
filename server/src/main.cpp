// trinim-server: dedicated server bootstrap.
//
// Two invocation forms:
//
//   trinim-server +exec <server.cfg>                        (FXServer-style)
//   trinim-server <data/server.toml> <data/gameplay.toml>   (internal dev loop)
//
// The cfg form loads everything an operator cares about (endpoints, hostname, ensure list,
// convars) from a single file next to the binary. The TOML form stays for our own dev
// harness; it skips the TCP listener.

#include "cfg.hpp"
#include "config.hpp"
#include "log.hpp"
#include "manifest.hpp"
#include "net.hpp"
#include "resources.hpp"

#include <protocol/permissions.hpp>

#include <atomic>
#include <csignal>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>
#include <unordered_set>

#ifdef _WIN32
#  include <windows.h>
#endif

namespace fs = std::filesystem;

namespace {

bool launched_from_explorer() {
#ifdef _WIN32
    DWORD list[2] = {};
    return GetConsoleProcessList(list, 2) == 1;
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

Usage:

  trinim-server +exec server.cfg
  trinim-server data\server.toml data\gameplay.toml     (internal dev)

The cfg form reads an FXServer-style server.cfg:

  endpoint_add_tcp "0.0.0.0:30120"
  sv_hostname "My TriniM Server"
  sv_maxclients 32
  ensure chat
  ensure trinim.characters

See runtime/server.cfg.example for the full template.
)";
    pause_for_user();
    return 2;
}

std::atomic<bool> g_running { true };

#ifdef _WIN32
BOOL WINAPI console_ctrl(DWORD ctrl) {
    if (ctrl == CTRL_C_EVENT || ctrl == CTRL_BREAK_EVENT || ctrl == CTRL_CLOSE_EVENT) {
        g_running.store(false);
        return TRUE;
    }
    return FALSE;
}
#endif

void print_banner() {
    std::cout << "----------------------------------------\n"
              << " TriniM server 0.1.0                   \n"
              << "----------------------------------------\n";
}

int run_cfg(const fs::path& cfg_path) {
    trinim::server::ServerCfg cfg;
    try { cfg = trinim::server::load_server_cfg(cfg_path); }
    catch (const std::exception& e) { trinim::log::error_(std::string("cfg: ") + e.what()); return 1; }

    print_banner();
    trinim::log::info("hostname: " + cfg.sv_hostname);
    trinim::log::info("game    : " + cfg.sv_gameName);
    trinim::log::info("capacity: " + std::to_string(cfg.sv_maxclients));

    const auto base = cfg.source.parent_path();

    // Resource search path: operator's `resources/` next to the cfg, then the shipped
    // `trinim/system_resources/`.
    std::vector<fs::path> search_roots = {
        base / "resources",
        base / "trinim" / "system_resources",
    };

    std::vector<trinim::server::ResourceManifest> resources;
    std::unordered_set<std::string> ensure(cfg.start_resources.begin(), cfg.start_resources.end());

    for (const auto& root : search_roots) {
        auto found = trinim::server::discover_resources(root);
        for (auto& r : found) {
            if (!ensure.empty() && !ensure.count(r.id)) continue;   // not ensured: skip
            resources.push_back(std::move(r));
        }
    }

    trinim::log::info("resources:");
    for (const auto& r : resources) {
        std::string perms;
        for (const auto& p : r.declared_permissions) { if (!perms.empty()) perms += ","; perms += p; }
        trinim::log::info("  - " + r.id + "  v" + r.version + "  perms=[" + perms + "]");
    }

    // Report unresolved `ensure` entries.
    for (const auto& want : cfg.start_resources) {
        const auto it = std::find_if(resources.begin(), resources.end(),
                                     [&](const auto& r) { return r.id == want; });
        if (it == resources.end()) trinim::log::warn("ensure '" + want + "' did not resolve to any resource");
    }

    // Bind every endpoint. TCP only for now; UDP is routed through the same table but
    // ignored at bind-time.
    trinim::server::Listener listener(cfg.sv_hostname, cfg.sv_maxclients);
    int bound = 0;
    for (const auto& ep : cfg.endpoints) {
        if (ep.proto != "tcp") continue;
        std::string err;
        if (listener.bind(ep.host, ep.port, err)) ++bound;
        else trinim::log::error_("bind " + ep.host + ":" + std::to_string(ep.port) + " failed: " + err);
    }
    if (bound == 0) {
        trinim::log::error_("no TCP endpoints bound — add `endpoint_add_tcp \"0.0.0.0:30120\"` to " + cfg_path.filename().string());
        return 1;
    }

#ifdef _WIN32
    ::SetConsoleCtrlHandler(console_ctrl, TRUE);
#else
    std::signal(SIGINT,  [](int){ g_running.store(false); });
    std::signal(SIGTERM, [](int){ g_running.store(false); });
#endif

    listener.start();
    trinim::log::info("server up — press Ctrl+C to stop");

    while (g_running.load()) std::this_thread::sleep_for(std::chrono::milliseconds(200));

    trinim::log::info("shutting down...");
    listener.stop();
    return 0;
}

int run_toml(const fs::path& server_toml, const fs::path& gameplay_toml) {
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

    const fs::path base = gameplay_toml.parent_path();
    const fs::path resources_dir =
        gameplay.resources_dir.is_absolute() ? gameplay.resources_dir : (base.parent_path() / gameplay.resources_dir);
    const auto resources = trinim::server::discover_resources(resources_dir);

    trinim::log::info(std::string("resources at ") + resources_dir.string() +
                      ": " + std::to_string(resources.size()) + " found");
    for (const auto& r : resources) {
        std::string perms;
        for (const auto& p : r.declared_permissions) { if (!perms.empty()) perms += ","; perms += p; }
        trinim::log::info("  - " + r.id + "  v" + r.version + "  perms=[" + perms + "]");
    }

    trinim::log::info("preflight OK — pass +exec server.cfg to actually bind endpoints");
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    struct PauseGuard { ~PauseGuard() { pause_for_user(); } } pause_guard;

    if (argc <= 1) return usage();

    const std::string a1 = argv[1];
    if (a1 == "+exec" && argc >= 3) {
        return run_cfg(fs::path(argv[2]));
    }
    if (argc == 3) {
        return run_toml(fs::path(argv[1]), fs::path(argv[2]));
    }
    return usage();
}
