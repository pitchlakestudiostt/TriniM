// Winsock TCP listener for TriniM. One thread per accepted session, one line-delimited
// JSON frame per message. Intentionally small — the real transport will move to
// GameNetworkingSockets. For now we need a reliable bridge so trinim-client can actually
// talk to trinim-server, which is what the launcher is waiting on.
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace trinim::server {

struct ServerCfg;

struct SessionInfo {
    std::uint32_t id = 0;
    std::string   peer_address;
    std::string   display_name;
};

class Listener {
public:
    Listener(std::string hostname, int max_clients);
    ~Listener();

    bool bind(const std::string& host, std::uint16_t port, std::string& error);
    void start();   // launches an accept thread per bound socket
    void stop();

    std::vector<SessionInfo> sessions() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace trinim::server
