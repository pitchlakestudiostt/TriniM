// trinim-client: native driver for one Join. The launcher spawns one per session.
// This bootstrap parses the CLI and emits an echo of the parsed state on stdout, so the
// launcher's JSON event loop sees a valid start record. Transport + extension IPC land
// in the next iteration.

#include "cli.hpp"

#include <protocol/messages.hpp>

#include <nlohmann/json.hpp>

#include <iostream>
#include <stdexcept>

#ifdef _WIN32
#  include <windows.h>
#endif

using Json = nlohmann::json;

namespace {

void emit(const Json& record) {
  std::cout << record.dump() << '\n' << std::flush;
}

bool launched_from_explorer() {
#ifdef _WIN32
  DWORD list[2] = {};
  return GetConsoleProcessList(list, 2) == 1;
#else
  return false;
#endif
}

void pause_for_user() {
  if (!launched_from_explorer()) return;
  std::cerr << "\nPress Enter to close this window...";
  std::cin.get();
}

}  // namespace

int main(int argc, char** argv) {
  struct PauseGuard { ~PauseGuard() { pause_for_user(); } } pause_guard;

  if (argc <= 1) {
    std::cerr <<
R"(trinim-client — native join driver (one process per Join).

This is a CLI tool the launcher spawns with the right flags. If you opened it directly,
you probably meant to run the launcher window instead:

    cd launcher
    pnpm tauri dev

For CLI usage, pass --help to see the full flag surface.
)";
    return 2;
  }

  trinim::client::Cli cli;
  try {
    cli = trinim::client::parse(argc, argv);
  } catch (const std::exception& e) {
    if (std::string(e.what()) == "help") {
      std::cerr << trinim::client::help_text();
      return 0;
    }
    std::cerr << "trinim-client: " << e.what() << "\n\n";
    std::cerr << trinim::client::help_text();
    return 2;
  }

  // Start record: a single JSON line describing what we received. Mirrors the SixM
  // adapter/active/login triplet on launch so the launcher can wire the event loop today.
  Json start = {
    {"type", "adapter"},
    {"adapter", cli.adapter.empty() ? "unset" : cli.adapter},
    {"transport", cli.transport},
    {"address", cli.address},
    {"pinned", cli.tls_pin.has_value()},
    {"larp_pid", cli.game_pid.value_or(0)},
    {"shared_world", cli.shared_world},
    {"require_runtime_ready", cli.require_runtime_ready},
    {"require_spawn_target", cli.require_spawn_target},
    {"interactive", cli.interactive},
  };
  emit(start);

  // Readiness probes exit early and quietly.
  if (cli.larp_check) {
    emit({{"type", "active"}, {"ok", false}, {"reason", "adapter-not-wired"}});
    return 2;  // SixM returns 2 when the required capability is unavailable
  }

  if (cli.larp_status.has_value()) {
    emit({{"type", "runtime_observation"}, {"pid", *cli.larp_status}, {"attached", false}});
    return 0;
  }

  if (cli.address.empty()) {
    emit({{"type", "stopped"}, {"reason", "no-address"}});
    return 2;
  }

  // No transport yet — report leaving and exit. The launcher sees a clean end-of-session line.
  emit({{"type", "leaving"}, {"reason", "transport-not-wired-in-this-build"}});
  emit({{"type", "stopped"}, {"ok", true}});
  return 0;
}
