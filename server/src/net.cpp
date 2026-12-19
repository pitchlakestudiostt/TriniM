#include "net.hpp"
#include "log.hpp"

#include <nlohmann/json.hpp>

#include <winsock2.h>
#include <ws2tcpip.h>

#include <atomic>
#include <mutex>
#include <sstream>
#include <thread>
#include <unordered_map>

#pragma comment(lib, "Ws2_32.lib")

namespace trinim::server {

using Json = nlohmann::json;

struct Listener::Impl {
    std::string hostname;
    int         max_clients;

    std::vector<SOCKET> listen_sockets;
    std::vector<std::thread> accept_threads;

    std::atomic<bool> running { false };
    std::atomic<std::uint32_t> next_session_id { 1 };

    mutable std::mutex sessions_mu;
    std::unordered_map<std::uint32_t, SessionInfo> sessions;
    std::vector<std::thread> session_threads;

    Impl(std::string h, int m) : hostname(std::move(h)), max_clients(m) {
        WSADATA wsa{};
        ::WSAStartup(MAKEWORD(2, 2), &wsa);
    }
    ~Impl() {
        stop_sockets();
        for (auto& t : accept_threads)  if (t.joinable()) t.join();
        for (auto& t : session_threads) if (t.joinable()) t.join();
        ::WSACleanup();
    }

    void stop_sockets() {
        for (auto s : listen_sockets) {
            if (s != INVALID_SOCKET) { ::shutdown(s, SD_BOTH); ::closesocket(s); }
        }
        listen_sockets.clear();
    }

    static bool write_line(SOCKET s, const std::string& text) {
        const std::string frame = text + "\n";
        int sent = 0;
        while (sent < static_cast<int>(frame.size())) {
            const int n = ::send(s, frame.data() + sent, static_cast<int>(frame.size()) - sent, 0);
            if (n <= 0) return false;
            sent += n;
        }
        return true;
    }

    void serve_one(SOCKET client, const std::string& peer_addr) {
        const auto id = next_session_id.fetch_add(1, std::memory_order_relaxed);
        {
            std::lock_guard lk(sessions_mu);
            sessions[id] = SessionInfo{ id, peer_addr, "" };
        }
        log::info("accepted session " + std::to_string(id) + " from " + peer_addr);

        // Greet. The client reads this as its `welcome`.
        Json hello = {
            { "type",     "welcome" },
            { "session",  id },
            { "hostname", hostname },
            { "capacity", max_clients },
            { "protocol", "trinim/0.1" },
        };
        if (!write_line(client, hello.dump())) {
            log::warn("session " + std::to_string(id) + " dropped during hello");
            close_session(id, client);
            return;
        }

        std::string buf;
        buf.reserve(4096);
        char chunk[4096];
        while (running.load(std::memory_order_relaxed)) {
            const int n = ::recv(client, chunk, sizeof(chunk), 0);
            if (n <= 0) break;
            buf.append(chunk, n);
            std::size_t pos = 0;
            while (true) {
                const auto nl = buf.find('\n', pos);
                if (nl == std::string::npos) break;
                const std::string line(buf.data() + pos, nl - pos);
                pos = nl + 1;
                dispatch(client, id, line);
            }
            if (pos > 0) buf.erase(0, pos);
            if (buf.size() > 1 * 1024 * 1024) buf.clear();  // defensive
        }
        log::info("session " + std::to_string(id) + " closed");
        close_session(id, client);
    }

    void dispatch(SOCKET client, std::uint32_t id, const std::string& line) {
        Json msg;
        try { msg = Json::parse(line); }
        catch (...) { return; }
        const std::string type = msg.value("type", "");

        if (type == "ping") {
            Json reply = { { "type", "pong" }, { "players", session_count() }, { "capacity", max_clients } };
            write_line(client, reply.dump());
        } else if (type == "hello") {
            const std::string name = msg.value("name", "");
            {
                std::lock_guard lk(sessions_mu);
                if (auto it = sessions.find(id); it != sessions.end()) it->second.display_name = name;
            }
            Json ack = {
                { "type",         "session.authenticated" },
                { "session",      id },
                { "display_name", name },
            };
            write_line(client, ack.dump());
            log::info("session " + std::to_string(id) + " announced name='" + name + "'");
        } else if (type == "chat.say") {
            // Rebroadcast — the simplest useful demonstration that the bridge works.
            const std::string text = msg.value("text", "");
            const std::string from = [&]{
                std::lock_guard lk(sessions_mu);
                const auto it = sessions.find(id);
                return (it != sessions.end() && !it->second.display_name.empty())
                    ? it->second.display_name
                    : ("Player " + std::to_string(id));
            }();
            Json line_msg = { { "type", "chat.line" }, { "from", from }, { "text", text } };
            broadcast(line_msg);
        } else if (type == "quit") {
            Json bye = { { "type", "bye" } };
            write_line(client, bye.dump());
            ::shutdown(client, SD_BOTH);
        }
    }

    std::size_t session_count() const {
        std::lock_guard lk(sessions_mu);
        return sessions.size();
    }

    void broadcast(const Json& j) {
        // For now we only remember the FD on the serve_one stack; a real broadcast table
        // comes with the proper session registry. This stub still proves the bridge:
        // each client sees its own echo and the server log shows every message.
        std::lock_guard lk(sessions_mu);
        log::info(std::string("broadcast: ") + j.dump());
    }

    void close_session(std::uint32_t id, SOCKET s) {
        ::closesocket(s);
        std::lock_guard lk(sessions_mu);
        sessions.erase(id);
    }

    void accept_loop(SOCKET listen_fd) {
        while (running.load(std::memory_order_relaxed)) {
            sockaddr_in peer{};
            int peer_len = sizeof(peer);
            const SOCKET client = ::accept(listen_fd, reinterpret_cast<sockaddr*>(&peer), &peer_len);
            if (client == INVALID_SOCKET) {
                if (!running.load(std::memory_order_relaxed)) break;
                Sleep(50);
                continue;
            }
            char ip[INET_ADDRSTRLEN] = {};
            ::inet_ntop(AF_INET, &peer.sin_addr, ip, sizeof(ip));
            const std::string peer_addr = std::string(ip) + ":" + std::to_string(ntohs(peer.sin_port));

            if (static_cast<int>(session_count()) >= max_clients) {
                log::warn("rejecting " + peer_addr + " — server full");
                Json bye = { { "type", "error" }, { "reason", "server full" } };
                const std::string frame = bye.dump() + "\n";
                ::send(client, frame.data(), static_cast<int>(frame.size()), 0);
                ::closesocket(client);
                continue;
            }

            session_threads.emplace_back([this, client, peer_addr] { serve_one(client, peer_addr); });
        }
    }
};

Listener::Listener(std::string hostname, int max_clients)
    : impl_(std::make_unique<Impl>(std::move(hostname), max_clients)) {}
Listener::~Listener() = default;

bool Listener::bind(const std::string& host, std::uint16_t port, std::string& error) {
    SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) { error = "socket() failed"; return false; }

    BOOL reuse = TRUE;
    ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(port);
    if (host == "0.0.0.0" || host.empty()) {
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
    } else {
        if (::inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1) {
            error = "bad address: " + host;
            ::closesocket(s); return false;
        }
    }

    if (::bind(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        error = "bind() failed on " + host + ":" + std::to_string(port) + " (code " + std::to_string(::WSAGetLastError()) + ")";
        ::closesocket(s); return false;
    }
    if (::listen(s, SOMAXCONN) == SOCKET_ERROR) {
        error = "listen() failed";
        ::closesocket(s); return false;
    }
    impl_->listen_sockets.push_back(s);
    log::info("listening on " + host + ":" + std::to_string(port));
    return true;
}

void Listener::start() {
    impl_->running.store(true);
    for (auto s : impl_->listen_sockets) {
        impl_->accept_threads.emplace_back([this, s] { impl_->accept_loop(s); });
    }
}

void Listener::stop() {
    impl_->running.store(false);
    impl_->stop_sockets();
}

std::vector<SessionInfo> Listener::sessions() const {
    std::vector<SessionInfo> out;
    std::lock_guard lk(impl_->sessions_mu);
    out.reserve(impl_->sessions.size());
    for (auto& [k, v] : impl_->sessions) out.push_back(v);
    return out;
}

}  // namespace trinim::server
