// trinim:directory:client — heartbeat to a trinim-directory service.
//
// Reads these from server.cfg (via the context's set_vars-equivalent later; for now from
// env vars so the operator can configure without rebuilding):
//
//     TRINIM_DIRECTORY_URL   e.g. "http://directory.example.com:30200"
//     TRINIM_DIRECTORY_HOST  the public address to publish (vps IP, or hostname)
//     TRINIM_DIRECTORY_PORT  defaults to 30120 if unset
//     TRINIM_DIRECTORY_SECRET the string you'll use to update/delete the entry
//
// The component polls trinim:server:main (via the service table) every 30 s for live
// player count + hostname + mode, then posts one announce frame.
//
// HTTP is hand-rolled on Winsock (one POST, no TLS). Put nginx/Cloudflare in front of
// the directory for public use — this client is HTTP-only by design.

#include <component/icomponent.hpp>
#include <component/services.hpp>

#include <nlohmann/json.hpp>

#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "Ws2_32.lib")

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

namespace {

using Json = nlohmann::json;

std::string env_or(const char* key, const char* fallback) {
    const char* v = std::getenv(key);
    return (v && *v) ? v : (fallback ? fallback : "");
}

// Splits "http://host:port/path" into (host, port, path). Only http:// scheme supported.
bool split_url(const std::string& url, std::string& host, std::uint16_t& port, std::string& path) {
    const std::string scheme = "http://";
    if (url.compare(0, scheme.size(), scheme) != 0) return false;
    const auto rest = url.substr(scheme.size());
    const auto slash = rest.find('/');
    const auto hp = (slash == std::string::npos) ? rest : rest.substr(0, slash);
    path = (slash == std::string::npos) ? "/" : rest.substr(slash);
    const auto colon = hp.find(':');
    if (colon == std::string::npos) { host = hp; port = 80; }
    else {
        host = hp.substr(0, colon);
        port = static_cast<std::uint16_t>(std::atoi(hp.c_str() + colon + 1));
        if (port == 0) port = 80;
    }
    return !host.empty();
}

bool send_all(SOCKET s, const char* buf, std::size_t n) {
    int sent = 0;
    while (sent < static_cast<int>(n)) {
        const int w = ::send(s, buf + sent, static_cast<int>(n) - sent, 0);
        if (w <= 0) return false;
        sent += w;
    }
    return true;
}

// Minimal POST — opens TCP, writes an HTTP/1.1 request with Content-Length, reads back
// up to 4 KiB (just enough for the status line + the "ok" body the directory returns).
int http_post_json(const std::string& host, std::uint16_t port,
                   const std::string& path, const std::string& body) {
    addrinfo hints{};
    hints.ai_family   = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    addrinfo* result = nullptr;
    const auto port_str = std::to_string(port);
    if (::getaddrinfo(host.c_str(), port_str.c_str(), &hints, &result) != 0 || !result) return -1;

    SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) { ::freeaddrinfo(result); return -1; }

    // 5 second connect timeout: block-mode socket with SO_SNDTIMEO/RCVTIMEO.
    DWORD timeout_ms = 5000;
    ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms));
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms));

    if (::connect(s, result->ai_addr, static_cast<int>(result->ai_addrlen)) == SOCKET_ERROR) {
        ::closesocket(s); ::freeaddrinfo(result); return -1;
    }
    ::freeaddrinfo(result);

    std::string req;
    req.reserve(body.size() + 256);
    req += "POST ";       req += path;        req += " HTTP/1.1\r\n";
    req += "Host: ";      req += host;        req += "\r\n";
    req += "User-Agent: trinim-directory-client/0.1\r\n";
    req += "Content-Type: application/json\r\n";
    req += "Content-Length: "; req += std::to_string(body.size()); req += "\r\n";
    req += "Connection: close\r\n\r\n";
    req += body;

    int status = -1;
    if (send_all(s, req.data(), req.size())) {
        char buf[4096] = {};
        int total = 0;
        while (total < static_cast<int>(sizeof(buf)) - 1) {
            const int n = ::recv(s, buf + total, static_cast<int>(sizeof(buf)) - 1 - total, 0);
            if (n <= 0) break;
            total += n;
        }
        // "HTTP/1.1 200 OK\r\n" → read the integer after the first space.
        for (int i = 0; i < total - 4; ++i) {
            if (buf[i] == ' ') { status = std::atoi(buf + i + 1); break; }
        }
    }
    ::closesocket(s);
    return status;
}

struct DirectoryClient final : public trinim::component::IComponent {
    trinim::component::ComponentContext* ctx = nullptr;

    std::string url;
    std::string host_published;
    std::uint16_t port_published = 30120;
    std::string secret;
    std::string dir_host;
    std::string dir_path;
    std::uint16_t dir_port = 30200;

    // Published metadata
    std::string hostname_pub;
    std::string description_pub;
    std::string mode_pub;
    std::string game_pub;
    int         capacity_pub = 32;

    std::atomic<bool> running { false };
    std::thread worker;

    const char* name()    const override { return "trinim:directory:client"; }
    const char* version() const override { return "0.1.0"; }

    bool initialize(trinim::component::ComponentContext* c) override {
        ctx = c;
        url            = env_or("TRINIM_DIRECTORY_URL",    "");
        host_published = env_or("TRINIM_DIRECTORY_HOST",   "");
        port_published = static_cast<std::uint16_t>(std::atoi(env_or("TRINIM_DIRECTORY_PORT", "30120").c_str()));
        secret         = env_or("TRINIM_DIRECTORY_SECRET", "");

        hostname_pub    = env_or("TRINIM_DIRECTORY_HOSTNAME",    "TriniM Server");
        description_pub = env_or("TRINIM_DIRECTORY_DESCRIPTION", "");
        mode_pub        = env_or("TRINIM_DIRECTORY_MODE",        "freeroam");
        game_pub        = env_or("TRINIM_DIRECTORY_GAME",        "larp");
        capacity_pub    = std::atoi(env_or("TRINIM_DIRECTORY_CAPACITY", "32").c_str());
        if (capacity_pub <= 0) capacity_pub = 32;

        if (url.empty() || host_published.empty() || secret.empty()) {
            if (c) c->log("info", "trinim:directory:client idle — set TRINIM_DIRECTORY_URL/HOST/SECRET to publish");
            return true;
        }
        if (!split_url(url, dir_host, dir_port, dir_path)) {
            if (c) c->log("warn", ("trinim:directory:client bad URL: " + url).c_str());
            return true;
        }
        if (dir_path.empty() || dir_path == "/") dir_path = "/v1/announce";
        else if (dir_path.back() == '/')        dir_path += "v1/announce";
        else                                    dir_path += "/v1/announce";

        if (c) c->log("info", ("trinim:directory:client → " + url).c_str());
        running.store(true);
        worker = std::thread([this]{ loop(); });
        return true;
    }

    void shutdown() override {
        running.store(false);
        if (worker.joinable()) worker.join();
    }

    void loop() {
        // First announcement fires 1 s in so the server has time to settle.
        auto next = std::chrono::steady_clock::now() + std::chrono::seconds(1);
        while (running.load()) {
            const auto now = std::chrono::steady_clock::now();
            if (now < next) { std::this_thread::sleep_for(std::chrono::milliseconds(200)); continue; }
            next = now + std::chrono::seconds(30);
            try_announce();
        }
    }

    void try_announce() {
        auto* main_svc = reinterpret_cast<trinim::services::IServerMain*>(
            ctx ? ctx->get_service(trinim::services::kServerMain) : nullptr);
        auto* tcp = reinterpret_cast<trinim::services::INetTcpServer*>(
            ctx ? ctx->get_service(trinim::services::kNetTcpServer) : nullptr);
        if (!main_svc || !tcp) return;

        // The welcome frame already carries everything we need; piggyback it as the
        // announcement body. Keep it cheap: pull current session count from the TCP
        // service and let trinim:server:main's hostname/mode defaults fall through.
        const std::size_t players = tcp->active_sessions();

        Json body = {
            {"hostname",    hostname_pub},
            {"description", description_pub},
            {"host",        host_published},
            {"port",        port_published},
            {"mode",        mode_pub},
            {"game",        game_pub},
            {"capacity",    capacity_pub},
            {"players",     players},
            {"protocol",    "trinim/0.1"},
            {"secret",      secret},
        };

        const std::string s = body.dump();
        const int code = http_post_json(dir_host, dir_port, dir_path, s);
        if (ctx) {
            const std::string msg = "directory announce → " + std::to_string(code);
            ctx->log(code == 200 ? "info" : "warn", msg.c_str());
        }
    }
};

}  // namespace

extern "C" __declspec(dllexport) trinim::component::IComponent* CreateComponent() {
    static DirectoryClient g_instance;
    return &g_instance;
}
