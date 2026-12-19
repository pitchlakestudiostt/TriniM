#include "pipe_server.hpp"
#include "game_bridge.hpp"

#include <nlohmann/json.hpp>

#include <string>
#include <sstream>
#include <vector>

namespace trinim::hook {

using Json = nlohmann::json;

namespace {

std::string pipe_name() {
  std::ostringstream o;
  o << R"(\\.\pipe\trinim-hook.)" << GetCurrentProcessId();
  return o.str();
}

bool write_line(HANDLE pipe, const std::string& text) {
  DWORD w = 0;
  const std::string with_nl = text + "\n";
  return WriteFile(pipe, with_nl.data(), static_cast<DWORD>(with_nl.size()), &w, nullptr);
}

}  // namespace

void PipeServer::run(GameBridge& bridge, volatile LONG* shutdown_flag) {
  const std::string name = pipe_name();
  while (!InterlockedCompareExchange(shutdown_flag, 0, 0)) {
    HANDLE pipe = CreateNamedPipeA(
      name.c_str(),
      PIPE_ACCESS_DUPLEX,
      PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
      1,                                   // one instance; one client at a time
      8 * 1024, 8 * 1024,
      1000,                                // default timeout
      nullptr);
    if (pipe == INVALID_HANDLE_VALUE) {
      Sleep(250);
      continue;
    }
    if (!ConnectNamedPipe(pipe, nullptr) && GetLastError() != ERROR_PIPE_CONNECTED) {
      CloseHandle(pipe);
      continue;
    }
    serve_one(pipe, bridge, shutdown_flag);
    DisconnectNamedPipe(pipe);
    CloseHandle(pipe);
  }
}

void PipeServer::serve_one(HANDLE pipe, GameBridge& bridge, volatile LONG* shutdown_flag) {
  // Greeting so the client knows it reached a real TriniHook.
  Json hello = {
    {"type", "hook.hello"},
    {"pid", static_cast<unsigned long>(GetCurrentProcessId())},
    {"version", "0.1.0"},
    {"game", bridge.game_fingerprint()},
  };
  if (!write_line(pipe, hello.dump())) return;

  std::string buffer;
  buffer.reserve(4096);

  while (!InterlockedCompareExchange(shutdown_flag, 0, 0)) {
    char chunk[4096];
    DWORD got = 0;
    if (!ReadFile(pipe, chunk, sizeof(chunk), &got, nullptr) || got == 0) return;
    buffer.append(chunk, got);

    std::size_t pos = 0;
    while (true) {
      const auto nl = buffer.find('\n', pos);
      if (nl == std::string::npos) break;
      dispatch(buffer.data() + pos, nl - pos, bridge, pipe);
      pos = nl + 1;
    }
    if (pos > 0) buffer.erase(0, pos);
    if (buffer.size() > 1024 * 1024) buffer.clear();  // defensive — drop malformed stream
  }
}

void PipeServer::dispatch(const char* data, std::size_t len, GameBridge& bridge, HANDLE pipe) {
  Json request;
  try {
    request = Json::parse(data, data + len);
  } catch (...) {
    return;  // ignore malformed frames; a healthy client never sends them
  }

  const auto id     = request.value("id", Json(nullptr));
  const auto method = request.value("method", std::string{});
  const auto args   = request.value("args", Json::object());

  Json reply;
  reply["id"] = id;

  try {
    if (method == "ping") {
      reply["result"] = Json::object({ {"pong", true} });
    } else if (method == "game.frame") {
      reply["result"] = bridge.frame_counter();
    } else if (method == "game.draw_text") {
      bridge.draw_text(
        args.value("text", std::string{}),
        args.value("x", 0.5f),
        args.value("y", 0.5f));
      reply["result"] = true;
    } else if (method == "game.native") {
      // `{ hash, args: [...] }` — forwards to the native dispatcher when the game map lands.
      reply["result"] = bridge.call_native(
        args.value("hash", static_cast<std::uint64_t>(0)),
        args.value("args", Json::array()));
    } else {
      reply["error"] = "unknown method: " + method;
    }
  } catch (const std::exception& e) {
    reply["error"] = e.what();
  }

  write_line(pipe, reply.dump());
}

}  // namespace trinim::hook
