// Winsock TCP client for TriniM. Connects to the server, sends a hello line, pumps
// replies to stdout as JSON events the launcher can parse.
//
// Thread model: one owner constructs Connection; the reader thread calls on_event_ for
// every incoming JSON record; any thread may call send() concurrently (serialized with
// an internal mutex). stopped() is a cross-thread signal so the main loop can wake as
// soon as the server drops us.
#pragma once

#include <nlohmann/json.hpp>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

namespace trinim::client {

using Json = nlohmann::json;

class Connection {
public:
    using EventFn = std::function<void(const Json&)>;

    explicit Connection(EventFn on_event);
    ~Connection();

    Connection(const Connection&)            = delete;
    Connection& operator=(const Connection&) = delete;

    bool connect(const std::string& host, std::uint16_t port, std::string& error);

    // Serialises every write on the socket; safe to call from multiple threads.
    bool send(const Json& msg);

    // Reads until the peer closes. Call from a dedicated thread.
    void run_blocking();

    // Idempotent. Closes the socket (any blocked recv returns), flips stopped().
    void close();

    // True once the connection is no longer serviceable — either close() was called
    // or recv() returned 0/error. Pair with wait_for_stop() for event-driven waits.
    bool stopped() const { return stopped_.load(std::memory_order_acquire); }

    // Block up to `ms`. Returns true when stopped() becomes true, false on timeout.
    bool wait_for_stop(unsigned ms);

private:
    void mark_stopped();

    EventFn on_event_;

    std::mutex              send_mu_;          // guards every ::send() on socket_
    unsigned long long      socket_ = 0;       // holds SOCKET as opaque bits
    std::atomic<bool>       stopped_ { false };
    std::mutex              stop_mu_;
    std::condition_variable stop_cv_;
};

}  // namespace trinim::client
