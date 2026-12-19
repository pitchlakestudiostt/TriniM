// trinim-client: native driver for one Join. The launcher spawns one per session.
//
// With an --address we open a TCP connection, send hello, read server events to stdout
// as JSON lines, and (optionally) take stdin for interactive chat. Without one, we fall
// back to the dry-emit behaviour so the launcher can still probe us.

#include "cli.hpp"
#include "net.hpp"
#include "pipe_client.hpp"

#include <protocol/messages.hpp>

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>

#ifdef _WIN32
#  include <windows.h>
#endif

using Json = nlohmann::json;

namespace {

std::mutex g_out_mu;

void emit(const Json& record) {
    std::lock_guard lk(g_out_mu);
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

bool split_hostport(const std::string& spec, std::string& host, std::uint16_t& port) {
    const auto colon = spec.rfind(':');
    if (colon == std::string::npos) { host = spec; port = 30120; return true; }
    host = spec.substr(0, colon);
    const long v = std::strtol(spec.c_str() + colon + 1, nullptr, 10);
    if (v <= 0 || v > 65535) return false;
    port = static_cast<std::uint16_t>(v);
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    struct PauseGuard { ~PauseGuard() { pause_for_user(); } } pause_guard;

    if (argc <= 1) {
        std::cerr <<
R"(trinim-client — native join driver.

Usage: trinim-client [options] <address[:port]>

  --adapter larp                target game adapter
  --larp-pid <N>                PID of the attached game process
  --transport tcp               (default; only option today)
  --login-stdin 1               read a login token from stdin (first line, LF)
  --interactive 1               keep stdin open for `quit` / chat lines

Without arguments this is a no-op CLI.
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

    emit({
        {"type", "adapter"},
        {"adapter", cli.adapter.empty() ? "unset" : cli.adapter},
        {"transport", cli.transport},
        {"address", cli.address},
        {"larp_pid", cli.game_pid.value_or(0)},
    });

    if (cli.larp_check) {
        emit({{"type", "active"}, {"ok", false}, {"reason", "adapter-not-wired"}});
        return 2;
    }
    if (cli.larp_status.has_value()) {
        emit({{"type", "runtime_observation"}, {"pid", *cli.larp_status}, {"attached", false}});
        return 0;
    }

    if (cli.address.empty()) {
        emit({{"type", "stopped"}, {"reason", "no-address"}});
        return 2;
    }

    std::string host;
    std::uint16_t port = 30120;
    if (!split_hostport(cli.address, host, port)) {
        emit({{"type", "stopped"}, {"reason", "bad-address"}, {"address", cli.address}});
        return 2;
    }

    // Credential pickup.
    std::string login_token;
    if (cli.login_stdin) {
        if (!std::getline(std::cin, login_token)) {
            emit({{"type", "stopped"}, {"reason", "login-stdin-empty"}});
            return 2;
        }
        if (login_token.size() > 4096) {
            emit({{"type", "stopped"}, {"reason", "login-stdin-too-large"}});
            return 2;
        }
    } else if (cli.login_file) {
        std::ifstream f(*cli.login_file);
        if (f) std::getline(f, login_token);
        if (login_token.size() > 4096) login_token.clear();
    } else if (cli.login_inline) {
        login_token = *cli.login_inline;
        if (login_token.size() > 4096) login_token.clear();
    }

    emit({{"type", "login"}, {"ok", !login_token.empty()}});

    trinim::client::Connection conn([&](const Json& msg) {
        emit({{"type", msg.value("type", std::string{"server_event"})}, {"server", msg}});
    });

    std::string err;
    if (!conn.connect(host, port, err)) {
        emit({{"type", "stopped"}, {"reason", "connect-failed"}, {"error", err}});
        return 1;
    }
    emit({{"type", "connected"}, {"host", host}, {"port", port}});

    // Hello.
    conn.send({ {"type", "hello"},
                {"protocol", "trinim/0.1"},
                {"client",   "trinim-client/0.1.0"},
                {"name",     "Player"},
                {"larp_pid", cli.game_pid.value_or(0)},
                {"has_token", !login_token.empty()} });

    // Hook pipe: if the launcher passed a game pid, try attaching to the in-process
    // extension. Runs in its own threads — doesn't block connect-to-server.
    std::unique_ptr<trinim::client::HookBridge> hook;
    std::thread hook_reader;
    std::thread hook_connector;
    if (cli.game_pid.has_value() && *cli.game_pid != 0) {
        hook = std::make_unique<trinim::client::HookBridge>([&](const auto& ev) {
            // Each frame surfaces on stdout as {"type":"hook", "event": ...} so the
            // launcher can show real evidence we're inside the game.
            emit({ {"type", "hook"}, {"event", ev} });
        });
        const unsigned long pid = *cli.game_pid;
        hook_connector = std::thread([&, pid]{
            std::string err;
            emit({ {"type", "hook.attaching"}, {"pid", pid} });
            if (hook->connect(pid, 30000, err)) {
                emit({ {"type", "hook.attached"}, {"pid", pid} });
                // Kick off a game.info request so the user sees real module data.
                hook->send({ {"method", "game.info"}, {"id", 1} });
                hook->send({ {"method", "ping"},      {"id", 2} });
                hook_reader = std::thread([&]{ hook->run_blocking(); });
            } else {
                emit({ {"type", "hook.attach_failed"}, {"pid", pid}, {"error", err} });
            }
        });
    }

    // Pinger: every 5 s. Wakes early on close via wait_for_stop so shutdown is prompt.
    std::thread pinger([&]{
        while (!conn.stopped()) {
            if (conn.wait_for_stop(5000)) break;
            conn.send({ {"type", "ping"} });
        }
    });

    // Interactive stdin — only read when the launcher asked for it.
    std::thread stdin_reader;
    std::atomic<bool> quit_requested { false };
    if (cli.interactive) {
        stdin_reader = std::thread([&]{
            std::string line;
            while (!conn.stopped() && std::getline(std::cin, line)) {
                if (line == "quit") {
                    quit_requested.store(true);
                    conn.send({ {"type", "quit"} });
                    break;
                }
                if (!line.empty() && line.size() <= 400) {
                    conn.send({ {"type", "chat.say"}, {"text", line} });
                }
            }
        });
    }

    // Reader thread for the TCP connection.
    std::thread reader_tcp([&]{ conn.run_blocking(); });

    // Main waits on the Connection's stop signal — one-shot, no polling.
    conn.wait_for_stop(static_cast<unsigned>(cli.timeout_ms.value_or(0)) ? *cli.timeout_ms : 60u * 60u * 1000u);
    conn.close();
    if (hook) hook->close();

    if (reader_tcp.joinable())    reader_tcp.join();
    if (pinger.joinable())        pinger.join();
    if (hook_connector.joinable()) hook_connector.join();
    if (hook_reader.joinable())   hook_reader.join();
    if (stdin_reader.joinable()) {
#ifdef _WIN32
        HANDLE in = ::GetStdHandle(STD_INPUT_HANDLE);
        if (in) ::CancelIoEx(in, nullptr);
#endif
        stdin_reader.join();
    }

    emit({{"type", "stopped"}, {"ok", true}, {"user_quit", quit_requested.load()}});
    return 0;
}
