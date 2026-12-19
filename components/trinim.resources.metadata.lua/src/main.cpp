// trinim:resources:metadata:lua — fxmanifest.lua (and __resource.lua, resource.toml)
// reader. Hands structured Manifest records to the resources:core component.
#include <component/icomponent.hpp>
#include <component/services.hpp>

#include <toml++/toml.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

struct OwnedManifest {
    std::string id;
    std::string version;
    std::string description;
    std::vector<std::string> server_scripts;
    std::vector<std::string> permissions;
    std::string config_file;

    std::vector<const char*> server_scripts_c;
    std::vector<const char*> permissions_c;
    trinim::services::IResourceMetadata::Manifest view{};

    void publish() {
        server_scripts_c.clear();
        for (auto& s : server_scripts) server_scripts_c.push_back(s.c_str());
        permissions_c.clear();
        for (auto& s : permissions) permissions_c.push_back(s.c_str());
        view.id              = id.c_str();
        view.version         = version.c_str();
        view.description     = description.c_str();
        view.server_scripts  = server_scripts_c.data();
        view.n_server_scripts = server_scripts_c.size();
        view.permissions     = permissions_c.data();
        view.n_permissions   = permissions_c.size();
        view.config_file     = config_file.c_str();
    }
};

std::string read_all(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return "";
    std::string out((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    out.erase(std::remove(out.begin(), out.end(), '\r'), out.end());
    return out;
}

std::string strip_comments(const std::string& src) {
    static const std::regex line_comment("--[^\\n]*");
    return std::regex_replace(src, line_comment, "");
}

std::string parse_quoted(const std::string& s) {
    const auto q1 = s.find_first_of("\"'");
    if (q1 == std::string::npos) return "";
    const char q = s[q1];
    const auto q2 = s.find(q, q1 + 1);
    if (q2 == std::string::npos) return "";
    return s.substr(q1 + 1, q2 - q1 - 1);
}

std::vector<std::string> parse_table(const std::string& s) {
    std::vector<std::string> out;
    const auto brace = s.find('{');
    if (brace == std::string::npos) return out;
    const auto close = s.find('}', brace);
    if (close == std::string::npos) return out;
    static const std::regex lit("[\"']([^\"']*)[\"']");
    const std::string body = s.substr(brace + 1, close - brace - 1);
    for (auto it = std::sregex_iterator(body.begin(), body.end(), lit); it != std::sregex_iterator(); ++it) {
        out.push_back((*it)[1].str());
    }
    return out;
}

bool starts_with_word(const std::string& line, const std::string& word) {
    if (line.size() <= word.size()) return false;
    if (line.compare(0, word.size(), word) != 0) return false;
    const char next = line[word.size()];
    return next == ' ' || next == '\t' || next == '(' || next == '\'' || next == '"' || next == '{';
}

bool parse_fxmanifest(const fs::path& f, OwnedManifest& m) {
    const auto text = strip_comments(read_all(f));
    if (text.empty()) return false;
    std::istringstream ss(text);
    std::string line;
    while (std::getline(ss, line)) {
        if (starts_with_word(line, "version"))      m.version     = parse_quoted(line);
        if (starts_with_word(line, "description"))  m.description = parse_quoted(line);
        if (starts_with_word(line, "trinim_config"))m.config_file = parse_quoted(line);
        if (starts_with_word(line, "server_script")) {
            auto s = parse_quoted(line); if (!s.empty()) m.server_scripts.push_back(std::move(s));
        }
        if (starts_with_word(line, "server_scripts")) {
            for (auto& e : parse_table(line)) m.server_scripts.push_back(std::move(e));
        }
        if (starts_with_word(line, "trinim_permission")) {
            auto p = parse_quoted(line); if (!p.empty()) m.permissions.push_back(std::move(p));
        }
    }
    return true;
}

bool parse_resource_toml(const fs::path& f, OwnedManifest& m) {
    try {
        toml::table t = toml::parse_file(f.string());
        const auto* r = t.get_as<toml::table>("resource");
        if (!r) return false;
        if (auto v = r->get("id"))          if (auto s = v->value<std::string>()) m.id = *s;
        if (auto v = r->get("version"))     if (auto s = v->value<std::string>()) m.version = *s;
        if (auto v = r->get("description")) if (auto s = v->value<std::string>()) m.description = *s;
        if (auto v = r->get("config"))      if (auto s = v->value<std::string>()) m.config_file = *s;
        if (auto* arr = r->get_as<toml::array>("scripts"))
            for (auto& e : *arr) if (auto s = e.value<std::string>()) m.server_scripts.push_back(*s);
        if (auto* arr = r->get_as<toml::array>("permissions"))
            for (auto& e : *arr) if (auto s = e.value<std::string>()) m.permissions.push_back(*s);
        return true;
    } catch (...) { return false; }
}

struct ResourceMetadata final : public trinim::services::IResourceMetadata, public trinim::component::IComponent {
    std::vector<std::unique_ptr<OwnedManifest>> cache;

    const char* name()    const override { return "trinim:resources:metadata:lua"; }
    const char* version() const override { return "0.1.0"; }

    bool initialize(trinim::component::ComponentContext* ctx) override {
        if (ctx) {
            ctx->put_service(trinim::services::kResourcesMetadataLua, static_cast<trinim::services::IResourceMetadata*>(this));
            ctx->log("info", "trinim:resources:metadata:lua online");
        }
        return true;
    }
    void shutdown() override { cache.clear(); }

    const Manifest* read(const char* folder_abs_path, const char** error_out) override {
        static thread_local std::string err;
        if (!folder_abs_path) { err = "null folder"; if (error_out) *error_out = err.c_str(); return nullptr; }
        const fs::path folder(folder_abs_path);
        auto m = std::make_unique<OwnedManifest>();
        m->id = folder.filename().string();
        bool ok = false;
        const fs::path fx  = folder / "fxmanifest.lua";
        const fs::path alt = folder / "__resource.lua";
        const fs::path toml = folder / "resource.toml";
        if (fs::exists(fx))       ok = parse_fxmanifest(fx,   *m);
        else if (fs::exists(alt)) ok = parse_fxmanifest(alt,  *m);
        else if (fs::exists(toml))ok = parse_resource_toml(toml, *m);
        if (!ok) { err = "no fxmanifest.lua / __resource.lua / resource.toml in " + folder.string();
                   if (error_out) *error_out = err.c_str(); return nullptr; }
        m->publish();
        auto* raw = m.get();
        cache.push_back(std::move(m));
        return &raw->view;
    }
};

}  // namespace

extern "C" __declspec(dllexport) trinim::component::IComponent* CreateComponent() {
    static ResourceMetadata g_instance;
    return &g_instance;
}
