#pragma once

#include <windows.h>
#include <cstddef>

namespace trinim::hook {

class GameBridge;

// Serves `\\.\pipe\trinim-hook.<pid>`. One client at a time (the trinim-client.exe companion).
// Messages are UTF-8 JSON lines; `{"method":"<name>","args":{...},"id":<n>}` in,
// `{"id":<n>,"result":...}` or `{"id":<n>,"error":"..."}` out.
class PipeServer {
public:
  void run(GameBridge& bridge, volatile LONG* shutdown_flag);

private:
  void serve_one(HANDLE pipe, GameBridge& bridge, volatile LONG* shutdown_flag);
  void dispatch(const char* line, std::size_t len, GameBridge& bridge, HANDLE pipe);
};

}  // namespace trinim::hook
