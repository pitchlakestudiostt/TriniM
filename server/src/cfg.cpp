#include "cfg.hpp"
#include "log.hpp"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

namespace fs = std::filesystem;

namespace trinim::server {

namespace {

std::vector<std::string> tokenize(std::string_view line) {
    std::vector<std::string> out;
    std::string current;
    bool in_quote = false;
    char quote = '"';

    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (in_quote) {
            if (c == quote) {
                in_quote = false;
                out.push_back(std::move(current));
                current.clear();
            } else if (c == '\\' && i + 1 < line.size()) {
                current.push_back(line[++i]);
            } else {
                current.push_back(c);
            }
        } else {
            if (c == '"' || c == '\'') {
                in_quote = true;
                quote = c;
            } else if (c == '#' || (c == '/' && i + 1 < line.size() && line[i + 1] == '/')) {
                break;  // rest of line is a comment
            } else if (c == ' ' || c == '\t') {
                if (!current.empty()) { out.push_back(std::move(current)); current.clear(); }
            } else {
                current.push_back(c);
            }
        }
    }
    if (!current.empty()) out.push_back(std::move(current));
    return out;
}

bool parse_endpoint(const std::string& spec, std::string& host, uint16_t& port) {
    const auto colon = spec.rfind(':');
    if (colon == std::string::npos) return false;
    host = spec.substr(0, colon);
    const std::string port_s = spec.substr(colon + 1);
    int v = 0;
    const auto r = std::from_chars(port_s.data(), port_s.data() + port_s.size(), v);
    if (r.ec != std::errc{} || v <= 0 || v > 65535) return false;
    port = static_cast<uint16_t>(v);
    // Strip wrapping brackets for IPv6, which FXServer accepts.
    if (!host.empty() && host.front() == '[' && host.back() == ']') {
        host = host.substr(1, host.size() - 2);
    }
    return true;
}

template <typename T>
void parse_int(const std::vector<std::string>& toks, T& out) {
    if (toks.size() < 2) return;
    int v = 0;
    const auto& s = toks[1];
    const auto r = std::from_chars(s.data(), s.data() + s.size(), v);
    if (r.ec == std::errc{}) out = static_cast<T>(v);
}

void parse_bool(const std::vector<std::string>& toks, bool& out) {
    if (toks.size() < 2) return;
    const auto& s = toks[1];
    out = (s == "1" || s == "true" || s == "yes" || s == "on");
}

void parse_string(const std::vector<std::string>& toks, std::string& out) {
    if (toks.size() >= 2) out = toks[1];
}

void apply_line(ServerCfg& cfg, const std::vector<std::string>& toks, const fs::path& base, int depth) {
    if (toks.empty()) return;
    const std::string& cmd = toks[0];

    if (cmd == "endpoint_add_tcp" || cmd == "endpoint_add_udp") {
        if (toks.size() < 2) return;
        Endpoint ep;
        ep.proto = (cmd == "endpoint_add_tcp") ? "tcp" : "udp";
        if (parse_endpoint(toks[1], ep.host, ep.port)) cfg.endpoints.push_back(std::move(ep));
        else log::warn(std::string("bad endpoint: ") + toks[1]);
        return;
    }

    if (cmd == "set" || cmd == "sets" || cmd == "setr") {
        if (toks.size() < 3) return;
        auto& table =
            cmd == "set"  ? cfg.set_vars :
            cmd == "sets" ? cfg.sets_vars : cfg.setr_vars;
        table[toks[1]] = toks[2];
        return;
    }

    if (cmd == "add_principal") {
        if (toks.size() < 3) return;
        cfg.principals.push_back({ toks[1], toks[2] });
        return;
    }

    if (cmd == "start" || cmd == "ensure") {
        if (toks.size() >= 2) {
            auto& v = cfg.start_resources;
            if (std::find(v.begin(), v.end(), toks[1]) == v.end()) v.push_back(toks[1]);
        }
        return;
    }
    if (cmd == "stop" && toks.size() >= 2) { cfg.stop_resources.push_back(toks[1]); return; }

    if (cmd == "exec" && toks.size() >= 2) {
        if (depth > 16) { log::warn("exec recursion too deep, ignoring"); return; }
        fs::path sub = toks[1];
        if (!sub.is_absolute()) sub = base / sub;
        // Recursive parse: reuse load_server_cfg to parse the sub-file into a temp cfg,
        // then merge the fields back into ours (except `source` which stays the outermost).
        ServerCfg nested = load_server_cfg(sub);
        for (auto& e : nested.endpoints)      cfg.endpoints.push_back(std::move(e));
        for (auto& p : nested.principals)     cfg.principals.push_back(std::move(p));
        for (auto& [k, v] : nested.set_vars)  cfg.set_vars[k]  = std::move(v);
        for (auto& [k, v] : nested.sets_vars) cfg.sets_vars[k] = std::move(v);
        for (auto& [k, v] : nested.setr_vars) cfg.setr_vars[k] = std::move(v);
        for (auto& r : nested.start_resources) {
            if (std::find(cfg.start_resources.begin(), cfg.start_resources.end(), r) == cfg.start_resources.end())
                cfg.start_resources.push_back(std::move(r));
        }
        for (auto& r : nested.stop_resources) cfg.stop_resources.push_back(std::move(r));
        if (!nested.sv_hostname.empty())    cfg.sv_hostname    = nested.sv_hostname;
        if (!nested.sv_projectName.empty()) cfg.sv_projectName = nested.sv_projectName;
        if (!nested.sv_projectDesc.empty()) cfg.sv_projectDesc = nested.sv_projectDesc;
        return;
    }

    if (cmd == "sv_hostname")     { parse_string(toks, cfg.sv_hostname);    return; }
    if (cmd == "sv_projectName")  { parse_string(toks, cfg.sv_projectName); return; }
    if (cmd == "sv_projectDesc")  { parse_string(toks, cfg.sv_projectDesc); return; }
    if (cmd == "sv_gameName")     { parse_string(toks, cfg.sv_gameName);    return; }
    if (cmd == "sv_licenseKey")   { parse_string(toks, cfg.sv_licenseKey);  return; }
    if (cmd == "sv_maxclients")   { parse_int(toks, cfg.sv_maxclients);     return; }
    if (cmd == "sv_scriptHookAllowed") { parse_bool(toks, cfg.sv_scriptHookAllowed); return; }
    if (cmd == "sv_logDir")       { parse_string(toks, cfg.sv_logDir);      return; }
    if (cmd == "sv_stateDir")     { parse_string(toks, cfg.sv_stateDir);    return; }
    if (cmd == "sv_db")           { parse_string(toks, cfg.sv_db);          return; }

    // Unknown — keep in the catch-all set table so Lua can read it later.
    if (toks.size() >= 2) cfg.set_vars[cmd] = toks[1];
}

void parse_file(ServerCfg& cfg, const fs::path& path, int depth) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error(std::string("cannot open cfg: ") + path.string());
    std::string line;
    int lineno = 0;
    while (std::getline(f, line)) {
        ++lineno;
        // Trim trailing CR for files edited on Windows.
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto toks = tokenize(line);
        if (toks.empty()) continue;
        try {
            apply_line(cfg, toks, path.parent_path(), depth);
        } catch (const std::exception& e) {
            log::warn(path.filename().string() + ":" + std::to_string(lineno) + ": " + e.what());
        }
    }
}

}  // namespace

ServerCfg load_server_cfg(const fs::path& path) {
    ServerCfg cfg;
    cfg.source = fs::absolute(path);
    parse_file(cfg, path, 0);
    return cfg;
}

}  // namespace trinim::server
