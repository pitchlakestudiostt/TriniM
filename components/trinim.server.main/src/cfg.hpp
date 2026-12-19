// FXServer-style server.cfg parser (copied from the old monolithic server/src/cfg.hpp).
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace trinim::server {

struct Endpoint { std::string proto; std::string host; std::uint16_t port; };
struct Principal { std::string identifier; std::string group; };

struct ServerCfg {
    std::filesystem::path source;
    std::vector<Endpoint> endpoints;
    std::string sv_hostname    = "TriniM server";
    std::string sv_projectName;
    std::string sv_projectDesc;
    std::string sv_gameName    = "larp";
    std::string sv_licenseKey;
    int         sv_maxclients  = 32;
    bool        sv_scriptHookAllowed = false;
    std::string sv_logDir   = "logs";
    std::string sv_stateDir = "state";
    std::string sv_db       = "state/gameplay.db";
    std::unordered_map<std::string, std::string> set_vars, sets_vars, setr_vars;
    std::vector<Principal>   principals;
    std::vector<std::string> start_resources;
    std::vector<std::string> stop_resources;
};

ServerCfg load_server_cfg(const std::filesystem::path& path);

}  // namespace trinim::server
