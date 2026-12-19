// Winsock TCP client for TriniM. Connects to the server, sends a hello line, pumps
// replies to stdout as JSON events the launcher can parse.
#pragma once

#include <nlohmann/json.hpp>

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>

namespace trinim::client {

using Json = nlohmann::json;

class Connection {
public:
    using EventFn = std::function<void(const Json&)>;

    explicit Connection(EventFn on_event);
    ~Connection();

    bool connect(const std::string& host, std::uint16_t port, std::string& error);
    bool send(const Json& msg);
    void run_blocking();   // reads until the peer closes, pumping events to on_event
    void close();

private:
    EventFn on_event_;
    unsigned long long socket_ { 0 };  // SOCKET held as a bag of bits so we don't leak <winsock2.h>
    std::atomic<bool>   running_ { false };
};

}  // namespace trinim::client
