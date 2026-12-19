#include "resources.hpp"
#include "log.hpp"
#include "manifest.hpp"

#include <toml++/toml.h>
#include <algorithm>

namespace fs = std::filesystem;

namespace trinim::server {

namespace {

std::string opt_string(const toml::table& res, const char* key, std::string fallback = "") {
    if (auto v = res.get(key); v) {
        if (auto s = v->value<std::string>()) return *s;
    }
    return fallback;
}

std::vector<std::string> opt_array(const toml::table& res, const char* key) {
    std::vector<std::string> out;
    if (const auto* arr = res.get_as<toml::array>(key)) {
        for (const auto& e : *arr) {
            if (auto s = e.value<std::string>()) out.push_back(*s);
        }
    }
    return out;
}

bool try_load_fxmanifest(const fs::path& dir, ResourceManifest& out) {
    if (!fs::exists(dir / "fxmanifest.lua") && !fs::exists(dir / "__resource.lua")) return false;
    try {
        const auto fx = load_fxmanifest(dir);
        out.path                 = dir;
        out.id                   = fx.id;
        out.name                 = fx.description.empty() ? fx.id : fx.description;
        out.version              = fx.version.empty() ? "0.0.0" : fx.version;
        out.description          = fx.description;
        out.scripts              = fx.server_scripts;
        out.config_file          = fx.config_file;
        out.declared_permissions = fx.permissions;
        return true;
    } catch (const std::exception& e) {
        log::warn(std::string("failed to load fxmanifest in ") + dir.string() + ": " + e.what());
        return false;
    }
}

bool try_load_toml(const fs::path& dir, ResourceManifest& out) {
    const auto f = dir / "resource.toml";
    if (!fs::exists(f)) return false;
    try {
        toml::table t = toml::parse_file(f.string());
        const auto* resource = t.get_as<toml::table>("resource");
        if (!resource) return false;
        out.path                 = dir;
        out.id                   = opt_string(*resource, "id");
        out.name                 = opt_string(*resource, "name");
        out.version              = opt_string(*resource, "version", "0.0.0");
        out.description          = opt_string(*resource, "description");
        out.scripts              = opt_array(*resource, "scripts");
        out.config_file          = opt_string(*resource, "config");
        out.declared_permissions = opt_array(*resource, "permissions");
        return !out.id.empty();
    } catch (const std::exception& e) {
        log::warn(std::string("failed to parse ") + f.string() + ": " + e.what());
        return false;
    }
}

void walk(const fs::path& root, std::vector<ResourceManifest>& out) {
    if (!fs::exists(root)) return;
    for (const auto& entry : fs::directory_iterator(root)) {
        if (!entry.is_directory()) continue;
        const auto name = entry.path().filename().string();
        // FiveM convention: `[category]/` folders aren't resources themselves; recurse.
        if (!name.empty() && name.front() == '[' && name.back() == ']') {
            walk(entry.path(), out);
            continue;
        }
        ResourceManifest m;
        if (try_load_fxmanifest(entry.path(), m) || try_load_toml(entry.path(), m)) {
            if (m.id.empty()) m.id = name;
            out.push_back(std::move(m));
        } else {
            log::warn("skipping folder without fxmanifest.lua or resource.toml: " + name);
        }
    }
}

}  // namespace

std::vector<ResourceManifest> discover_resources(const fs::path& resources_dir) {
    std::vector<ResourceManifest> out;
    if (!fs::exists(resources_dir)) {
        log::warn(std::string("resources directory not found: ") + resources_dir.string());
        return out;
    }
    walk(resources_dir, out);
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    return out;
}

}  // namespace trinim::server
