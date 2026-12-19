// Companion to adapters/vodka/TriniHook/pipe_server.*
//
// When the launcher gives us --larp-pid, we open \\.\pipe\trinim-hook.<pid> and pump the
// hook's JSON events out on stdout so the UI can show live evidence that we're attached
// inside the game process. Also serialises request/response with the hook (`ping`,
// `game.frame`, `game.info`) under a write mutex so multiple callers can share one pipe.
#pragma once

#include <nlohmann/json.hpp>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>

namespace trinim::client {

class HookBridge {
public:
    using Json = nlohmann::json;
    using EventFn = std::function<void(const Json&)>;

    explicit HookBridge(EventFn on_event);
    ~HookBridge();

    HookBridge(const HookBridge&)            = delete;
    HookBridge& operator=(const HookBridge&) = delete;

    // Opens the named pipe for the given game pid. Retries internally with a short
    // backoff for up to `retry_ms` ms — the hook may still be loading when the launcher
    // hands us the pid. Returns false with a human-readable `error` on hard failure.
    bool connect(unsigned long game_pid, unsigned retry_ms, std::string& error);

    // Fire-and-forget JSON request over the pipe. Thread-safe.
    bool send(const Json& msg);

    // Reader loop. Call from a dedicated thread; returns when the pipe closes.
    void run_blocking();

    // Idempotent.
    void close();

    bool stopped() const { return stopped_.load(std::memory_order_acquire); }
    bool wait_for_stop(unsigned ms);

private:
    void mark_stopped();

    EventFn                 on_event_;
    unsigned long long      pipe_ = 0;          // HANDLE held opaque
    std::mutex              send_mu_;
    std::atomic<bool>       stopped_ { false };
    std::mutex              stop_mu_;
    std::condition_variable stop_cv_;
};

}  // namespace trinim::client
