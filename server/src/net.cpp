#include "net.hpp"
#include "log.hpp"

#include <nlohmann/json.hpp>

#include <winsock2.h>
#include <ws2tcpip.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>

#pragma comment(lib, "Ws2_32.lib")

namespace trinim::server {

using Json = nlohmann::json;

namespace {
constexpr std::size_t kMaxFrameBytes = 64 * 1024;   // one JSON line hard cap
constexpr std::size_t kMaxBufferBytes = 256 * 1024; // in-flight read buffer
}  // namespace

// Per-session state. Owned by shared_ptr so the session thread and the sessions map
// can both hold it independently; whichever drops its ref last triggers the cleanup.
struct Session {
    std::uint32_t      id = 0;
    SOCKET             socket = INVALID_SOCKET;
    std::mutex         write_mu;          // every ::send() on this socket goes under this
    std::string        peer_address;
    std::string        display_name;
    std::atomic<bool>  alive { true };
};

struct Listener::Impl {
    std::string hostname;
    int         max_clients;

    std::vector<SOCKET>      listen_sockets;
    std::vector<std::thread> accept_threads;
    std::atomic<bool>        running { false };
    std::atomic<std::uint32_t> next_id { 1 };

    mutable std::mutex sessions_mu;
    std::unordered_map<std::uint32_t, std::shared_ptr<Session>> sessions;

    Impl(std::string h, int m) : hostname(std::move(h)), max_clients(m) {
        WSADATA w{};
        ::WSAStartup(MAKEWORD(2, 2), &w);
    }

    ~Impl() {
        // Shutdown ordering:
        //   1. flip running → session loops see it between recv/accept iterations
        //   2. close listen sockets → accept() returns INVALID_SOCKET immediately
        //   3. snapshot sessions and shutdown their sockets → any blocked recv returns
        //   4. join accept threads
        //   5. session threads are detached and will self-cleanup as they wake
        running.store(false);
        close_all_listen_sockets();
        std::vector<std::shared_ptr<Session>> snap;
        {
            std::lock_guard lk(sessions_mu);
            snap.reserve(sessions.size());
            for (auto& [_, s] : sessions) snap.push_back(s);
        }
        for (auto& s : snap) {
            std::lock_guard lk(s->write_mu);
            s->alive.store(false);
            if (s->socket != INVALID_SOCKET) {
                ::shutdown(s->socket, SD_BOTH);
                ::closesocket(s->socket);
                s->socket = INVALID_SOCKET;
            }
        }
        for (auto& t : accept_threads) if (t.joinable()) t.join();
        ::WSACleanup();
    }

    void close_all_listen_sockets() {
        for (auto s : listen_sockets) {
            if (s != INVALID_SOCKET) {
                ::shutdown(s, SD_BOTH);
                ::closesocket(s);
            }
        }
        listen_sockets.clear();
    }

    // Serializes every write on `s.socket`. Winsock allows concurrent send() on the same
    // socket, but interleaving partial writes will corrupt line framing. One mutex per
    // session makes that impossible without blocking unrelated sessions.
    bool send_frame(Session& s, const std::string& line) {
        if (!s.alive.load(std::memory_order_relaxed)) return false;
        std::lock_guard lk(s.write_mu);
        if (!s.alive.load(std::memory_order_relaxed) || s.socket == INVALID_SOCKET) return false;
        const std::string frame = line + "\n";
        int sent = 0;
        while (sent < static_cast<int>(frame.size())) {
            const int n = ::send(s.socket, frame.data() + sent, static_cast<int>(frame.size()) - sent, 0);
            if (n <= 0) {
                s.alive.store(false, std::memory_order_relaxed);
                return false;
            }
            sent += n;
        }
        return true;
    }

    // Snapshot the shared_ptrs under the sessions mutex, release the mutex, then send
    // to each session under its own write mutex. If a session disconnects mid-broadcast
    // its send_frame returns false harmlessly.
    void broadcast_all(const Json& msg, std::uint32_t except_id = 0) {
        std::vector<std::shared_ptr<Session>> snap;
        {
            std::lock_guard lk(sessions_mu);
            snap.reserve(sessions.size());
            for (auto& [id, s] : sessions) if (id != except_id) snap.push_back(s);
        }
        const std::string payload = msg.dump();
        for (auto& s : snap) send_frame(*s, payload);
    }

    std::size_t session_count() const {
        std::lock_guard lk(sessions_mu);
        return sessions.size();
    }

    void serve_session(std::shared_ptr<Session> self) {
        log::info("session " + std::to_string(self->id) + " from " + self->peer_address);

        const Json hello = {
            { "type", "welcome" },
            { "session", self->id },
            { "hostname", hostname },
            { "capacity", max_clients },
            { "protocol", "trinim/0.1" },
        };
        if (!send_frame(*self, hello.dump())) {
            cleanup_session(self->id);
            return;
        }

        std::string buf;
        buf.reserve(4096);
        char chunk[4096];
        while (self->alive.load() && running.load()) {
            const int n = ::recv(self->socket, chunk, sizeof(chunk), 0);
            if (n <= 0) break;
            buf.append(chunk, static_cast<std::size_t>(n));
            if (buf.size() > kMaxBufferBytes) {
                log::warn("session " + std::to_string(self->id) + " buffer overrun — dropping");
                send_frame(*self, R"({"type":"error","reason":"buffer_overrun"})");
                break;
            }
            std::size_t pos = 0;
            while (true) {
                const auto nl = buf.find('\n', pos);
                if (nl == std::string::npos) break;
                const auto len = nl - pos;
                if (len > kMaxFrameBytes) {
                    send_frame(*self, R"({"type":"error","reason":"frame_too_large"})");
                    pos = nl + 1;
                    continue;
                }
                dispatch(*self, std::string(buf.data() + pos, len));
                pos = nl + 1;
            }
            if (pos > 0) buf.erase(0, pos);
        }

        cleanup_session(self->id);
    }

    void dispatch(Session& s, const std::string& line) {
        Json msg;
        try { msg = Json::parse(line); }
        catch (...) {
            send_frame(s, R"({"type":"error","reason":"bad_json"})");
            return;
        }
        const std::string type = msg.value("type", std::string{});

        if (type == "ping") {
            const Json pong = {
                { "type", "pong" },
                { "players", static_cast<std::uint64_t>(session_count()) },
                { "capacity", max_clients },
            };
            send_frame(s, pong.dump());

        } else if (type == "hello") {
            const auto name = msg.value("name", std::string{});
            {
                std::lock_guard lk(s.write_mu);  // display_name is observable to broadcasts
                s.display_name = name;
            }
            const Json ack = {
                { "type", "session.authenticated" },
                { "session", s.id },
                { "display_name", name },
            };
            send_frame(s, ack.dump());
            log::info("session " + std::to_string(s.id) + " named='" + name + "'");

        } else if (type == "chat.say") {
            const auto text = msg.value("text", std::string{});
            if (text.empty() || text.size() > 400) {
                send_frame(s, R"({"type":"error","reason":"chat_bounds"})");
                return;
            }
            std::string from;
            {
                std::lock_guard lk(s.write_mu);
                from = s.display_name.empty() ? ("Player " + std::to_string(s.id)) : s.display_name;
            }
            const Json line_msg = { { "type", "chat.line" }, { "from", from }, { "text", text } };
            broadcast_all(line_msg);

        } else if (type == "quit") {
            send_frame(s, R"({"type":"bye"})");
            s.alive.store(false);
            std::lock_guard lk(s.write_mu);
            if (s.socket != INVALID_SOCKET) ::shutdown(s.socket, SD_BOTH);
        }
    }

    void cleanup_session(std::uint32_t id) {
        std::shared_ptr<Session> s;
        {
            std::lock_guard lk(sessions_mu);
            auto it = sessions.find(id);
            if (it == sessions.end()) return;
            s = it->second;
            sessions.erase(it);
        }
        s->alive.store(false);
        std::lock_guard lk(s->write_mu);
        if (s->socket != INVALID_SOCKET) {
            ::shutdown(s->socket, SD_BOTH);
            ::closesocket(s->socket);
            s->socket = INVALID_SOCKET;
        }
        log::info("session " + std::to_string(id) + " closed");
    }

    void accept_loop(SOCKET listen_fd) {
        while (running.load()) {
            sockaddr_in peer{};
            int peer_len = sizeof(peer);
            const SOCKET client = ::accept(listen_fd, reinterpret_cast<sockaddr*>(&peer), &peer_len);
            if (client == INVALID_SOCKET) {
                if (!running.load()) break;
                Sleep(50);
                continue;
            }
            char ip[INET_ADDRSTRLEN] = {};
            ::inet_ntop(AF_INET, &peer.sin_addr, ip, sizeof(ip));
            const std::string peer_addr = std::string(ip) + ":" + std::to_string(ntohs(peer.sin_port));

            if (static_cast<int>(session_count()) >= max_clients) {
                log::warn("rejecting " + peer_addr + " — server full");
                static constexpr char kFullFrame[] = "{\"type\":\"error\",\"reason\":\"server_full\"}\n";
                ::send(client, kFullFrame, sizeof(kFullFrame) - 1, 0);
                ::closesocket(client);
                continue;
            }

            auto sp = std::make_shared<Session>();
            sp->id = next_id.fetch_add(1);
            sp->socket = client;
            sp->peer_address = peer_addr;
            {
                std::lock_guard lk(sessions_mu);
                sessions.emplace(sp->id, sp);
            }
            // Detached thread: self-cleans on recv exit; the shared_ptr keeps the
            // Session alive until this thread ends.
            std::thread([this, sp]() mutable { serve_session(std::move(sp)); }).detach();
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
    } else if (::inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1) {
        error = "bad address: " + host;
        ::closesocket(s); return false;
    }

    if (::bind(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        error = "bind() failed on " + host + ":" + std::to_string(port) +
                " (code " + std::to_string(::WSAGetLastError()) + ")";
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
    impl_->close_all_listen_sockets();
}

std::vector<SessionInfo> Listener::sessions() const {
    std::vector<SessionInfo> out;
    std::lock_guard lk(impl_->sessions_mu);
    out.reserve(impl_->sessions.size());
    for (auto& [id, s] : impl_->sessions) {
        out.push_back(SessionInfo{ id, s->peer_address, s->display_name });
    }
    return out;
}

}  // namespace trinim::server
