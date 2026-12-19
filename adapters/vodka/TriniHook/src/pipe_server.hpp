#pragma once

#include <windows.h>
#include <cstddef>

namespace trinim::hook {

class GameBridge;

// Overlapped-I/O named-pipe server that wakes immediately when shutdown is requested.
// Signal shutdown by calling request_stop() (safe from DllMain's detach path or any
// other thread). The worker thread sees it before the next blocked wait.
class PipeServer {
public:
    PipeServer();
    ~PipeServer();

    PipeServer(const PipeServer&)            = delete;
    PipeServer& operator=(const PipeServer&) = delete;

    void run(GameBridge& bridge);
    void request_stop();                 // wakes any blocked overlapped wait

private:
    void serve_one(HANDLE pipe, GameBridge& bridge);
    void dispatch(const char* line, std::size_t len, GameBridge& bridge, HANDLE pipe);
    HANDLE wait_for_either(HANDLE pipe_event, DWORD timeout_ms);

    HANDLE cancel_event_ = nullptr;      // auto-reset not used — manual so it stays set
};

}  // namespace trinim::hook
