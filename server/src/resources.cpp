#include "resources.hpp"
#include "log.hpp"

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

}  // namespace

std::vector<ResourceManifest> discover_resources(const fs::path& resources_dir) {
  std::vector<ResourceManifest> out;
  if (!fs::exists(resources_dir)) {
    log::warn(std::string("resources directory not found: ") + resources_dir.string());
    return out;
  }

  for (const auto& entry : fs::directory_iterator(resources_dir)) {
    if (!entry.is_directory()) continue;
    const auto manifest_path = entry.path() / "resource.toml";
    if (!fs::exists(manifest_path)) {
      log::warn(std::string("skipping folder without resource.toml: ") + entry.path().filename().string());
      continue;
    }

    try {
      toml::table t = toml::parse_file(manifest_path.string());
      const auto* resource = t.get_as<toml::table>("resource");
      if (!resource) {
        log::warn(std::string("missing [resource] in ") + manifest_path.string());
        continue;
      }

      ResourceManifest m;
      m.path                 = entry.path();
      m.id                   = opt_string(*resource, "id");
      m.name                 = opt_string(*resource, "name");
      m.version              = opt_string(*resource, "version", "0.0.0");
      m.description          = opt_string(*resource, "description");
      m.scripts              = opt_array(*resource, "scripts");
      m.config_file          = opt_string(*resource, "config");
      m.declared_permissions = opt_array(*resource, "permissions");

      if (m.id.empty()) {
        log::warn(std::string("resource at ") + entry.path().string() + " has no id");
        continue;
      }
      out.push_back(std::move(m));
    } catch (const std::exception& e) {
      log::warn(std::string("failed to parse ") + manifest_path.string() + ": " + e.what());
    }
  }

  std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
  return out;
}

}  // namespace trinim::server
