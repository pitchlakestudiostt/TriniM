#include "cli.hpp"

#include <algorithm>
#include <charconv>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace trinim::client {

namespace {

[[noreturn]] void bad(const std::string& what) { throw std::runtime_error("bad argument: " + what); }

int as_int(std::string_view s, std::string_view flag) {
  int v = 0;
  const auto r = std::from_chars(s.data(), s.data() + s.size(), v);
  if (r.ec != std::errc{}) bad(std::string(flag) + "=" + std::string(s));
  return v;
}

unsigned long as_ulong(std::string_view s, std::string_view flag) {
  unsigned long v = 0;
  const auto r = std::from_chars(s.data(), s.data() + s.size(), v);
  if (r.ec != std::errc{}) bad(std::string(flag) + "=" + std::string(s));
  return v;
}

double as_double(std::string_view s, std::string_view flag) {
  try { return std::stod(std::string(s)); }
  catch (...) { bad(std::string(flag) + "=" + std::string(s)); }
}

// Flag table: each entry describes how to consume one argument into `out`.
// Keeping it as a small table matches SixM's style (each flag is a line of intent).
struct Handler {
  std::string_view name;
  // true = this flag takes a following argument
  bool takes_value;
  // consumer: argv[i] is the flag itself; `value` is argv[i+1] (or empty when takes_value=false)
  void (*apply)(Cli& out, std::string_view value);
};

#define FLAG(name, body) Handler{ name, true,  [](Cli& out, std::string_view value){ body; } }
#define BOOL_FLAG(name, body) Handler{ name, true,  [](Cli& out, std::string_view value){ (void)out; (void)value; body; } }
#define TOGGLE(name, body) Handler{ name, false, [](Cli& out, std::string_view){ body; } }

const Handler kFlags[] = {
  FLAG("--adapter",                 out.adapter = std::string(value)),
  FLAG("--larp-pid",                out.game_pid = as_ulong(value, "--larp-pid")),
  FLAG("--host-profile",            out.host_profile = std::string(value)),
  FLAG("--larp-provider-sha256",    out.provider_sha256 = std::string(value)),
  TOGGLE("--larp-check",            out.larp_check = true),
  FLAG("--larp-status",             out.larp_status = as_ulong(value, "--larp-status")),
  FLAG("--larp-presentation-status", out.presentation_status = std::string(value)),
  FLAG("--larp-remote-config",      out.remote_config = std::string(value)),
  TOGGLE("--larp-require-appearance", out.require_appearance = true),
  TOGGLE("--larp-mirror-model",     out.mirror_model = true),

  FLAG("--transport",               out.transport = std::string(value)),
  FLAG("--tls-ca",                  out.tls_ca = std::string(value)),
  FLAG("--tls-cert",                out.tls_cert = std::string(value)),
  FLAG("--tls-key",                 out.tls_key = std::string(value)),
  FLAG("--tls-pin",                 out.tls_pin = std::string(value)),
  FLAG("--domain",                  out.domain = std::string(value)),

  FLAG("--login",                   out.login_inline = std::string(value)),
  FLAG("--login-file",              out.login_file = std::string(value)),
  FLAG("--login-stdin",             out.login_stdin = (value == "1" || value == "true")),
  FLAG("--token-file",              out.token_file = std::string(value)),
  FLAG("--keys-file",               out.keys_file = std::string(value)),
  FLAG("--shared-world",            out.shared_world = (value == "1" || value == "true")),
  FLAG("--require-runtime-ready",   out.require_runtime_ready = (value == "1" || value == "true")),
  FLAG("--require-spawn-target",    out.require_spawn_target = (value == "1" || value == "true")),
  FLAG("--interactive",             out.interactive = (value == "1" || value == "true")),
  FLAG("--admission-radius",        out.admission_radius_m = as_double(value, "--admission-radius")),

  FLAG("--ipc-in",                  out.ipc_in = std::string(value)),
  FLAG("--ipc-out",                 out.ipc_out = std::string(value)),
  FLAG("--commands",                out.commands_inline = std::string(value)),
  FLAG("--commands-file",           out.commands_file = std::string(value)),
  FLAG("--content-root",            out.content_root = std::string(value)),
  FLAG("--content-cache",           out.content_cache = std::string(value)),
  FLAG("--resources",               out.resources_dir = std::string(value)),

  FLAG("--ui-overlay",              out.ui_overlay_pid = as_ulong(value, "--ui-overlay")),
  FLAG("--ui-host",                 out.ui_host = std::string(value)),
  FLAG("--ui-script",               out.ui_script = std::string(value)),
  TOGGLE("--ui-evidence",           out.ui_evidence = true),
  TOGGLE("--ui-keep-profiles",      out.ui_keep_profiles = true),
  FLAG("--ui-idle-ms",              out.ui_idle_ms = as_int(value, "--ui-idle-ms")),
  TOGGLE("--native-hud",            out.native_hud = true),

  FLAG("--world-presentation",      out.world_presentation = (value == "1" || value == "true")),
  FLAG("--tag-distance",            out.tag_distance = as_int(value, "--tag-distance")),
  FLAG("--tag-ids",                 out.tag_ids = as_int(value, "--tag-ids")),
  FLAG("--vehicles",                out.vehicles = (value == "1" || value == "true")),
  TOGGLE("--vehicle-drive",         out.vehicle_drive = true),
  TOGGLE("--vehicle-jump",          out.vehicle_jump = true),
  TOGGLE("--vehicle-trace",         out.vehicle_trace = true),
  FLAG("--voice-backend",           out.voice_backend = std::string(value)),
  FLAG("--voice-mode",              out.voice_mode = std::string(value)),
  FLAG("--voice-listen",            out.voice_listen = std::string(value)),
  FLAG("--voice-settings",          out.voice_settings = std::string(value)),
  FLAG("--voice-tone",              out.voice_tone = std::string(value)),

  FLAG("--repeat",                  out.repeat_count = as_int(value, "--repeat")),
  FLAG("--duration-ms",             out.duration_ms = as_int(value, "--duration-ms")),
  FLAG("--reload-ms",               out.reload_ms = as_int(value, "--reload-ms")),
  FLAG("--timeout-ms",              out.timeout_ms = as_int(value, "--timeout-ms")),
};

const Handler* find_handler(std::string_view name) {
  for (const auto& h : kFlags) if (h.name == name) return &h;
  return nullptr;
}

}  // namespace

Cli parse(int argc, char** argv) {
  Cli out;
  int i = 1;
  while (i < argc) {
    std::string_view a{argv[i]};
    if (a == "--help" || a == "-h") {
      throw std::runtime_error("help");
    }
    if (a.starts_with("--")) {
      const auto* h = find_handler(a);
      if (!h) bad("unknown flag " + std::string(a));
      if (h->takes_value) {
        if (i + 1 >= argc) bad("missing value for " + std::string(a));
        h->apply(out, std::string_view{argv[i + 1]});
        i += 2;
      } else {
        h->apply(out, {});
        ++i;
      }
      continue;
    }
    // positional: server address
    if (out.address.empty()) {
      out.address = std::string(a);
      ++i;
      continue;
    }
    bad("unexpected positional: " + std::string(a));
  }
  return out;
}

std::string help_text() {
  return
R"(trinim-client — native join driver (one process per Join)

Usage:
  trinim-client [options] <address[:port]>

Adapter / game:
  --adapter <name>              larp | limited | marker
  --larp-pid <PID>              target game process
  --host-profile <name>         pinned host build
  --larp-provider-sha256 <hex>  pinned in-process extension DLL
  --larp-check                  probe target presence, exit 0 if attached, 2 if not
  --larp-status <PID>           dump the extension's status record for a PID

Networking:
  --transport {tcp|…}
  --tls-ca <path>  --tls-cert <path>  --tls-key <path>
  --tls-pin <base64-SPKI>       hard-pin the server's SPKI
  --domain <name>               expected certificate CN

Auth / session:
  --login <token>  |  --login-file <path>  |  --login-stdin 1
  --shared-world 1              bind pose to the shared world frame
  --require-runtime-ready 1     wait for extension readiness
  --require-spawn-target 1      require server-issued spawn target
  --admission-radius <m>        current-location admission bound
  --interactive 1               keep stdin open for 'quit' etc.

UI / overlay:
  --ui-overlay <PID>  --ui-host <addr>  --ui-script <path>
  --native-hud                  ViceHook-drawn HUD instead of CEF

Gameplay:
  --world-presentation 1        accept server clock/weather/density
  --tag-distance 0..100         player-tag reach (0 disables)
  --tag-ids {0|1}               show authoritative ID in tag
  --vehicles 1                  opt into C013 vehicles

Output:
  JSON records on stdout, one per line, types:
    adapter, active, login, runtime_observation, runtime_spawn_observed,
    runtime_resume_observed, runtime_current_admission, runtime_admission_declined,
    runtime_resume_declined, observation_suspended, leaving, stopped, rtt
)";
}

}  // namespace trinim::client
