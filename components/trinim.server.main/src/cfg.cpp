#include "cfg.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace trinim::server {

namespace {

std::vector<std::string> tokenize(std::string_view line) {
    std::vector<std::string> out;
    std::string cur;
    bool in_quote = false;
    char q = '"';
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (in_quote) {
            if (c == q) { in_quote = false; out.push_back(std::move(cur)); cur.clear(); }
            else if (c == '\\' && i + 1 < line.size()) cur.push_back(line[++i]);
            else cur.push_back(c);
        } else {
            if (c == '"' || c == '\'') { in_quote = true; q = c; }
            else if (c == '#' || (c == '/' && i + 1 < line.size() && line[i + 1] == '/')) break;
            else if (c == ' ' || c == '\t') { if (!cur.empty()) { out.push_back(std::move(cur)); cur.clear(); } }
            else cur.push_back(c);
        }
    }
    if (!cur.empty()) out.push_back(std::move(cur));
    return out;
}

bool parse_endpoint(const std::string& spec, std::string& host, std::uint16_t& port) {
    const auto colon = spec.rfind(':');
    if (colon == std::string::npos) return false;
    host = spec.substr(0, colon);
    const std::string p = spec.substr(colon + 1);
    int v = 0;
    const auto r = std::from_chars(p.data(), p.data() + p.size(), v);
    if (r.ec != std::errc{} || v <= 0 || v > 65535) return false;
    port = static_cast<std::uint16_t>(v);
    if (!host.empty() && host.front() == '[' && host.back() == ']') host = host.substr(1, host.size() - 2);
    return true;
}

void parse_file(ServerCfg& cfg, const fs::path& path, int depth);

void apply_line(ServerCfg& cfg, const std::vector<std::string>& toks, const fs::path& base, int depth) {
    if (toks.empty()) return;
    const std::string& cmd = toks[0];

    auto take_str = [&](std::string& out) { if (toks.size() >= 2) out = toks[1]; };
    auto take_int = [&](auto& out) {
        if (toks.size() < 2) return;
        int v = 0;
        const auto r = std::from_chars(toks[1].data(), toks[1].data() + toks[1].size(), v);
        if (r.ec == std::errc{}) out = static_cast<decltype(out)>(v);
    };
    auto take_bool = [&](bool& out) {
        if (toks.size() < 2) return;
        const auto& s = toks[1];
        out = (s == "1" || s == "true" || s == "yes" || s == "on");
    };

    if (cmd == "endpoint_add_tcp" || cmd == "endpoint_add_udp") {
        if (toks.size() < 2) return;
        Endpoint ep; ep.proto = (cmd == "endpoint_add_tcp") ? "tcp" : "udp";
        if (parse_endpoint(toks[1], ep.host, ep.port)) cfg.endpoints.push_back(std::move(ep));
        return;
    }
    if (cmd == "set" || cmd == "sets" || cmd == "setr") {
        if (toks.size() < 3) return;
        auto& table = cmd == "set" ? cfg.set_vars : cmd == "sets" ? cfg.sets_vars : cfg.setr_vars;
        table[toks[1]] = toks[2];
        return;
    }
    if (cmd == "add_principal" && toks.size() >= 3) { cfg.principals.push_back({toks[1], toks[2]}); return; }
    if ((cmd == "start" || cmd == "ensure") && toks.size() >= 2) {
        auto& v = cfg.start_resources;
        if (std::find(v.begin(), v.end(), toks[1]) == v.end()) v.push_back(toks[1]);
        return;
    }
    if (cmd == "stop" && toks.size() >= 2) { cfg.stop_resources.push_back(toks[1]); return; }
    if (cmd == "exec" && toks.size() >= 2) {
        if (depth > 16) return;
        fs::path sub = toks[1];
        if (!sub.is_absolute()) sub = base / sub;
        ServerCfg nested; nested.source = fs::absolute(sub);
        parse_file(nested, sub, depth + 1);
        for (auto& e : nested.endpoints) cfg.endpoints.push_back(std::move(e));
        for (auto& r : nested.start_resources) {
            if (std::find(cfg.start_resources.begin(), cfg.start_resources.end(), r) == cfg.start_resources.end())
                cfg.start_resources.push_back(std::move(r));
        }
        for (auto& [k, v] : nested.set_vars)  cfg.set_vars[k]  = std::move(v);
        for (auto& [k, v] : nested.sets_vars) cfg.sets_vars[k] = std::move(v);
        for (auto& [k, v] : nested.setr_vars) cfg.setr_vars[k] = std::move(v);
        return;
    }
    if (cmd == "sv_hostname")    { take_str(cfg.sv_hostname);    return; }
    if (cmd == "sv_projectName") { take_str(cfg.sv_projectName); return; }
    if (cmd == "sv_projectDesc") { take_str(cfg.sv_projectDesc); return; }
    if (cmd == "sv_gameName")    { take_str(cfg.sv_gameName);    return; }
    if (cmd == "sv_licenseKey")  { take_str(cfg.sv_licenseKey);  return; }
    if (cmd == "sv_maxclients")  { take_int(cfg.sv_maxclients);  return; }
    if (cmd == "sv_scriptHookAllowed") { take_bool(cfg.sv_scriptHookAllowed); return; }
    if (cmd == "sv_logDir")      { take_str(cfg.sv_logDir);      return; }
    if (cmd == "sv_stateDir")    { take_str(cfg.sv_stateDir);    return; }
    if (cmd == "sv_db")          { take_str(cfg.sv_db);          return; }
    if (toks.size() >= 2) cfg.set_vars[cmd] = toks[1];
}

void parse_file(ServerCfg& cfg, const fs::path& path, int depth) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open cfg: " + path.string());
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto toks = tokenize(line);
        if (toks.empty()) continue;
        apply_line(cfg, toks, path.parent_path(), depth);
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
