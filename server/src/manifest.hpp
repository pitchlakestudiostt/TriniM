// fxmanifest.lua parser.
//
// The DSL uses Lua's call syntax and metatable magic. A real implementation runs it in a
// Lua VM; this minimal parser reads the subset we need without one, so the server
// bootstrap doesn't require an embedded Lua. When we embed Lua for resources, this will
// stay as a fallback for the manifest preflight.
//
// Supported syntax (per line):
//   version      '0.1.0'
//   author       'me'
//   description  'something'
//   fx_version   'trinim-alpha'
//   games        { 'larp', 'gta5' }
//   client_script 'cl.lua'
//   server_script 'sv.lua'
//   shared_script 's.lua'
//   client_scripts { 'a.lua', 'b.lua' }
//   server_scripts { 'a.lua' }
//   files { 'ui/*.html', 'img/logo.png' }
//   ui_page      'html/ui.html'
//   nui_callback_strict_mode 'true'
//   trinim_config 'config.toml'
//   trinim_permission 'world.read'
//
// Double or single quoted strings. {...} table entries separated by commas.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace trinim::server {

struct ResourceFxManifest {
    std::filesystem::path path;         // folder on disk containing fxmanifest.lua
    std::string id;                     // derived from folder name

    std::string fx_version;
    std::vector<std::string> games;

    std::string version;
    std::string author;
    std::string description;
    std::string repository;

    std::vector<std::string> client_scripts;
    std::vector<std::string> server_scripts;
    std::vector<std::string> shared_scripts;
    std::vector<std::string> files;

    std::string ui_page;
    bool nui_callback_strict_mode = false;

    std::string config_file;                   // trinim_config
    std::vector<std::string> permissions;      // trinim_permission
};

ResourceFxManifest load_fxmanifest(const std::filesystem::path& folder);

}  // namespace trinim::server
