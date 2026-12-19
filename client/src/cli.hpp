// CLI for trinim-client: the same flag surface as SixM's sixm-client. One process per Join.
// The launcher (or a developer) hands us a server address, a credential, the target game PID
// and TLS pins, and we drive the whole session, writing JSON records on stdout as progress.
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace trinim::client {

struct Cli {
  // Adapter / game
  std::string adapter;                        // "larp" | "limited" | "marker" | ...
  std::optional<unsigned long> game_pid;      // --larp-pid (host-adapter PID)
  std::optional<std::string> host_profile;
  std::optional<std::string> provider_sha256; // --larp-provider-sha256 (pinned ext DLL hash)
  bool larp_check = false;
  std::optional<unsigned long> larp_status;
  std::optional<std::string> presentation_status;
  std::optional<std::string> remote_config;
  bool require_appearance = false;
  bool mirror_model = false;

  // Networking
  std::string transport = "tcp";              // tcp (future: gns, quic)
  std::optional<std::string> tls_ca;
  std::optional<std::string> tls_cert;
  std::optional<std::string> tls_key;
  std::optional<std::string> tls_pin;         // SPKI base64, hard-pinned
  std::optional<std::string> domain;          // expected cert CN
  std::string address;                        // positional: server address (host:port or host)
  int port = 0;                               // 0 means "take from address"

  // Auth / session
  std::optional<std::string> login_inline;    // --login <token>
  std::optional<std::string> login_file;      // --login-file <path>
  bool login_stdin = false;                   // --login-stdin 1
  std::optional<std::string> token_file;
  std::optional<std::string> keys_file;
  bool shared_world = false;
  bool require_runtime_ready = false;
  bool require_spawn_target = false;
  bool interactive = false;
  std::optional<double> admission_radius_m;   // --admission-radius

  // IPC / content
  std::optional<std::string> ipc_in;
  std::optional<std::string> ipc_out;
  std::optional<std::string> commands_inline;
  std::optional<std::string> commands_file;
  std::optional<std::string> content_root;
  std::optional<std::string> content_cache;
  std::optional<std::string> resources_dir;

  // UI / overlay
  std::optional<unsigned long> ui_overlay_pid;
  std::optional<std::string> ui_host;
  std::optional<std::string> ui_script;
  bool ui_evidence = false;
  bool ui_keep_profiles = false;
  std::optional<int> ui_idle_ms;
  bool native_hud = false;

  // Gameplay / features
  bool world_presentation = false;
  std::optional<int> tag_distance;            // 0..100 m
  std::optional<int> tag_ids;                 // 0 | 1
  bool vehicles = false;
  bool vehicle_drive = false;
  bool vehicle_jump = false;
  bool vehicle_trace = false;
  std::optional<std::string> voice_backend;
  std::optional<std::string> voice_mode;
  std::optional<std::string> voice_listen;
  std::optional<std::string> voice_settings;
  std::optional<std::string> voice_tone;

  // Timing
  std::optional<int> repeat_count;
  std::optional<int> duration_ms;
  std::optional<int> reload_ms;
  std::optional<int> timeout_ms;
};

// Parse argv. Throws std::runtime_error on unknown or malformed flags.
Cli parse(int argc, char** argv);

// Compact help text, matching the shape of `sixm-client --help`.
std::string help_text();

}  // namespace trinim::client
