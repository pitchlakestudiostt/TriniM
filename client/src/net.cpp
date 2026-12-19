#include "net.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <chrono>
#include <cstring>

#pragma comment(lib, "Ws2_32.lib")

namespace trinim::client {

namespace {

constexpr std::size_t kMaxFrameBytes  = 64  * 1024;
constexpr std::size_t kMaxBufferBytes = 256 * 1024;

struct WsaBoot {
    WsaBoot()  { WSADATA d{}; ::WSAStartup(MAKEWORD(2, 2), &d); }
    ~WsaBoot() { ::WSACleanup(); }
};
WsaBoot& winsock_boot() { static WsaBoot b; return b; }

SOCKET             as_socket(unsigned long long v) { return static_cast<SOCKET>(v); }
unsigned long long from_socket(SOCKET s)           { return static_cast<unsigned long long>(s); }

bool write_all(SOCKET s, const char* data, std::size_t n) {
    std::size_t sent = 0;
    while (sent < n) {
        const int w = ::send(s, data + sent, static_cast<int>(n - sent), 0);
        if (w <= 0) return false;
        sent += static_cast<std::size_t>(w);
    }
    return true;
}

}  // namespace

Connection::Connection(EventFn on_event) : on_event_(std::move(on_event)) {
    winsock_boot();
}

Connection::~Connection() { close(); }

bool Connection::connect(const std::string& host, std::uint16_t port, std::string& error) {
    SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) { error = "socket() failed"; return false; }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(port);
    if (::inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1) {
        addrinfo hints{};
        hints.ai_family   = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_protocol = IPPROTO_TCP;
        addrinfo* result = nullptr;
        const auto port_str = std::to_string(port);
        if (::getaddrinfo(host.c_str(), port_str.c_str(), &hints, &result) != 0 || !result) {
            error = "resolve failed for " + host;
            ::closesocket(s);
            return false;
        }
        std::memcpy(&addr, result->ai_addr, sizeof(sockaddr_in));
        ::freeaddrinfo(result);
    }

    if (::connect(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        error = "connect() failed (code " + std::to_string(::WSAGetLastError()) + ")";
        ::closesocket(s);
        return false;
    }
    socket_ = from_socket(s);
    stopped_.store(false, std::memory_order_release);
    return true;
}

bool Connection::send(const Json& msg) {
    if (stopped()) return false;
    const std::string frame = msg.dump() + "\n";
    std::lock_guard lk(send_mu_);
    if (stopped()) return false;
    const bool ok = write_all(as_socket(socket_), frame.data(), frame.size());
    if (!ok) mark_stopped();
    return ok;
}

void Connection::run_blocking() {
    std::string buf;
    buf.reserve(4096);
    char chunk[4096];

    while (!stopped()) {
        const int n = ::recv(as_socket(socket_), chunk, sizeof(chunk), 0);
        if (n <= 0) break;
        buf.append(chunk, static_cast<std::size_t>(n));
        if (buf.size() > kMaxBufferBytes) {
            on_event_(Json{ {"type", "parse_error"}, {"reason", "buffer_overrun"} });
            break;
        }
        std::size_t pos = 0;
        while (true) {
            const auto nl = buf.find('\n', pos);
            if (nl == std::string::npos) break;
            const auto len = nl - pos;
            if (len > kMaxFrameBytes) {
                on_event_(Json{ {"type", "parse_error"}, {"reason", "frame_too_large"} });
                pos = nl + 1;
                continue;
            }
            const std::string line(buf.data() + pos, len);
            pos = nl + 1;
            try {
                on_event_(Json::parse(line));
            } catch (...) {
                on_event_(Json{ {"type", "parse_error"}, {"raw", line} });
            }
        }
        if (pos > 0) buf.erase(0, pos);
    }
    mark_stopped();
}

void Connection::close() {
    if (stopped()) return;
    SOCKET s;
    {
        std::lock_guard lk(send_mu_);
        s = as_socket(socket_);
        socket_ = 0;
    }
    if (s != INVALID_SOCKET && s != 0) {
        ::shutdown(s, SD_BOTH);
        ::closesocket(s);
    }
    mark_stopped();
}

bool Connection::wait_for_stop(unsigned ms) {
    std::unique_lock lk(stop_mu_);
    return stop_cv_.wait_for(lk, std::chrono::milliseconds(ms), [this] { return stopped(); });
}

void Connection::mark_stopped() {
    bool was = stopped_.exchange(true, std::memory_order_acq_rel);
    if (!was) {
        std::lock_guard lk(stop_mu_);
        stop_cv_.notify_all();
    }
}

}  // namespace trinim::client
