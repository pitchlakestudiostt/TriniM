// FXServer-style server.cfg parser.
//
// Supports:
//   set   <key> <value>                 server-only convar
//   sets  <key> <value>                 server-and-client (replicated string)
//   setr  <key> <value>                 replicated per client (newer FXServer form)
//   endpoint_add_tcp "0.0.0.0:30120"
//   endpoint_add_udp "0.0.0.0:30120"
//   sv_hostname "..."
//   sv_maxclients 32
//   sv_projectName / sv_projectDesc / sv_licenseKey / sv_scriptHookAllowed / sv_gameName
//   sv_logDir / sv_stateDir / sv_db
//   add_principal "identifier:value" group.<name>
//   start  <resource-name>
//   ensure <resource-name>              (same as start, idempotent)
//   stop   <resource-name>
//   exec   <relative-path>              include another cfg
//   #     ... or //   comment
//
// Values can be bare words or "quoted strings". Multiple arguments are parsed with a
// simple state machine.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace trinim::server {

struct Endpoint {
    std::string proto;   // "tcp" or "udp"
    std::string host;    // "0.0.0.0", "127.0.0.1", ...
    uint16_t    port;
};

struct Principal {
    std::string identifier;   // e.g. "identifier.steam:1100..."
    std::string group;        // e.g. "group.admin"
};

struct ServerCfg {
    std::filesystem::path source;  // absolute path to the cfg file

    std::vector<Endpoint> endpoints;

    std::string sv_hostname    = "TriniM server";
    std::string sv_projectName;
    std::string sv_projectDesc;
    std::string sv_gameName    = "larp";
    std::string sv_licenseKey;
    int         sv_maxclients  = 32;
    bool        sv_scriptHookAllowed = false;

    std::string sv_logDir      = "logs";
    std::string sv_stateDir    = "state";
    std::string sv_db          = "state/gameplay.db";

    // Keyed convars (set/sets/setr).
    std::unordered_map<std::string, std::string> set_vars;
    std::unordered_map<std::string, std::string> sets_vars;
    std::unordered_map<std::string, std::string> setr_vars;

    std::vector<Principal>   principals;
    std::vector<std::string> start_resources;  // `ensure` + `start` entries, dedup preserving order
    std::vector<std::string> stop_resources;
};

// Parse `path`. Any `exec <subpath>` lines are followed recursively relative to `path`'s
// parent directory. Throws std::runtime_error on an unrecoverable syntax error.
ServerCfg load_server_cfg(const std::filesystem::path& path);

}  // namespace trinim::server
