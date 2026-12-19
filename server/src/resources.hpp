#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace trinim::server {

struct ResourceManifest {
  std::filesystem::path path;      // folder on disk
  std::string id;
  std::string name;
  std::string version;
  std::string description;
  std::vector<std::string> scripts;
  std::string config_file;         // filename inside path (empty if none)
  std::vector<std::string> declared_permissions;
};

// Walks `resources_dir` (one level deep) for folders containing resource.toml. Non-folders
// and folders without resource.toml are skipped with a warning.
std::vector<ResourceManifest> discover_resources(const std::filesystem::path& resources_dir);

}  // namespace trinim::server
