// net:tcp-server — the reliable TCP listener with per-session threads, write mutexes,
// and race-free shutdown. Carries the fixes from the audit sweep. Consumers register
// callbacks; this component owns all socket state.
#include <component/icomponent.hpp>
#include <component/services.hpp>

#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "Ws2_32.lib")

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace {

constexpr std::size_t kMaxFrameBytes  = 64  * 1024;
constexpr std::size_t kMaxBufferBytes = 256 * 1024;

struct Session {
    std::uint32_t id = 0;
    SOCKET        socket = INVALID_SOCKET;
    std::mutex    write_mu;
    std::string   peer_address;
    std::atomic<bool> alive { true };
};

struct TcpServer final : public trinim::services::INetTcpServer, public trinim::component::IComponent {
    trinim::component::ComponentContext* ctx = nullptr;

    std::string hostname;
    int max_clients = 32;

    std::vector<SOCKET>        listen_sockets;
    std::vector<std::thread>   accept_threads;
    std::atomic<bool>          running { false };
    std::atomic<std::uint32_t> next_id { 1 };

    SessionHandler    on_line_      = nullptr;
    LifecycleHandler  on_lifecycle_ = nullptr;
    void*             user_         = nullptr;

    mutable std::mutex sessions_mu;
    std::unordered_map<std::uint32_t, std::shared_ptr<Session>> sessions;

    // IComponent
    const char* name()    const override { return "net:tcp-server"; }
    const char* version() const override { return "0.1.0"; }

    bool initialize(trinim::component::ComponentContext* c) override {
        ctx = c;
        auto* base = reinterpret_cast<trinim::services::INetBase*>(c ? c->get_service(trinim::services::kNetBase) : nullptr);
        if (base) base->ensure_initialised();
        if (c) {
            c->put_service(trinim::services::kNetTcpServer, static_cast<trinim::services::INetTcpServer*>(this));
            c->log("info", "net:tcp-server online");
        }
        return true;
    }

    void shutdown() override {
        stop();
    }

    // INetTcpServer
    bool bind(const char* host, std::uint16_t port, const char** error_out) override {
        static thread_local std::string err;
        SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) { err = "socket() failed"; if (error_out) *error_out = err.c_str(); return false; }

        BOOL reuse = TRUE;
        ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port   = htons(port);
        if (!host || host[0] == 0 || std::string(host) == "0.0.0.0") {
            addr.sin_addr.s_addr = htonl(INADDR_ANY);
        } else if (::inet_pton(AF_INET, host, &addr.sin_addr) != 1) {
            err = "bad address: "; err += host;
            if (error_out) *error_out = err.c_str();
            ::closesocket(s); return false;
        }

        if (::bind(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
            err = "bind() failed (code " + std::to_string(::WSAGetLastError()) + ")";
            if (error_out) *error_out = err.c_str();
            ::closesocket(s); return false;
        }
        if (::listen(s, SOMAXCONN) == SOCKET_ERROR) {
            err = "listen() failed";
            if (error_out) *error_out = err.c_str();
            ::closesocket(s); return false;
        }
        listen_sockets.push_back(s);
        if (ctx) ctx->log("info", (std::string("listening on ") + host + ":" + std::to_string(port)).c_str());
        return true;
    }

    void start(const char* host_name, int max, SessionHandler on_line,
               LifecycleHandler on_lifecycle, void* user) override {
        hostname      = host_name ? host_name : "TriniM";
        max_clients   = max > 0 ? max : 32;
        on_line_      = on_line;
        on_lifecycle_ = on_lifecycle;
        user_         = user;
        running.store(true);
        for (auto s : listen_sockets) accept_threads.emplace_back([this, s]{ accept_loop(s); });
    }

    void stop() override {
        bool was = running.exchange(false);
        if (!was && accept_threads.empty() && listen_sockets.empty() && sessions.empty()) return;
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
            if (s->socket != INVALID_SOCKET) { ::shutdown(s->socket, SD_BOTH); ::closesocket(s->socket); s->socket = INVALID_SOCKET; }
        }
        for (auto& t : accept_threads) if (t.joinable()) t.join();
        accept_threads.clear();
    }

    bool send_to(std::uint32_t id, const char* line, std::size_t len) override {
        std::shared_ptr<Session> s;
        {
            std::lock_guard lk(sessions_mu);
            auto it = sessions.find(id);
            if (it == sessions.end()) return false;
            s = it->second;
        }
        return send_frame(*s, line, len);
    }

    void broadcast(const char* line, std::size_t len, std::uint32_t except) override {
        std::vector<std::shared_ptr<Session>> snap;
        {
            std::lock_guard lk(sessions_mu);
            snap.reserve(sessions.size());
            for (auto& [id, s] : sessions) if (id != except) snap.push_back(s);
        }
        for (auto& s : snap) send_frame(*s, line, len);
    }

    std::size_t active_sessions() const override {
        std::lock_guard lk(sessions_mu);
        return sessions.size();
    }

private:
    bool send_frame(Session& s, const char* line, std::size_t len) {
        if (!s.alive.load(std::memory_order_relaxed)) return false;
        std::lock_guard lk(s.write_mu);
        if (!s.alive.load(std::memory_order_relaxed) || s.socket == INVALID_SOCKET) return false;
        // Build frame on the stack to avoid extra alloc in the hot path when len is small.
        std::string frame;
        frame.reserve(len + 1);
        frame.append(line, len);
        frame.push_back('\n');
        int sent = 0;
        while (sent < static_cast<int>(frame.size())) {
            const int n = ::send(s.socket, frame.data() + sent, static_cast<int>(frame.size()) - sent, 0);
            if (n <= 0) { s.alive.store(false, std::memory_order_relaxed); return false; }
            sent += n;
        }
        return true;
    }

    void close_all_listen_sockets() {
        for (auto s : listen_sockets) if (s != INVALID_SOCKET) { ::shutdown(s, SD_BOTH); ::closesocket(s); }
        listen_sockets.clear();
    }

    void serve_session(std::shared_ptr<Session> self) {
        if (on_lifecycle_) on_lifecycle_(user_, self->id, "connected");

        std::string buf;
        buf.reserve(4096);
        char chunk[4096];
        while (self->alive.load() && running.load()) {
            const int n = ::recv(self->socket, chunk, sizeof(chunk), 0);
            if (n <= 0) break;
            buf.append(chunk, static_cast<std::size_t>(n));
            if (buf.size() > kMaxBufferBytes) {
                static constexpr char kErr[] = R"({"type":"error","reason":"buffer_overrun"})";
                send_frame(*self, kErr, sizeof(kErr) - 1);
                break;
            }
            std::size_t pos = 0;
            while (true) {
                const auto nl = buf.find('\n', pos);
                if (nl == std::string::npos) break;
                const auto len = nl - pos;
                if (len > kMaxFrameBytes) { pos = nl + 1; continue; }
                if (on_line_) on_line_(user_, self->id, self->peer_address.c_str(), buf.data() + pos, len);
                pos = nl + 1;
            }
            if (pos > 0) buf.erase(0, pos);
        }

        cleanup_session(self->id);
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
        if (s->socket != INVALID_SOCKET) { ::shutdown(s->socket, SD_BOTH); ::closesocket(s->socket); s->socket = INVALID_SOCKET; }
        if (on_lifecycle_) on_lifecycle_(user_, id, "disconnected");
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

            if (static_cast<int>(active_sessions()) >= max_clients) {
                static constexpr char kFull[] = "{\"type\":\"error\",\"reason\":\"server_full\"}\n";
                ::send(client, kFull, sizeof(kFull) - 1, 0);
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
            std::thread([this, sp]() mutable { serve_session(std::move(sp)); }).detach();
        }
    }
};

}  // namespace

extern "C" __declspec(dllexport) trinim::component::IComponent* CreateComponent() {
    static TcpServer g_instance;
    return &g_instance;
}
