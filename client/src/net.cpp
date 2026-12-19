#include "net.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>

#pragma comment(lib, "Ws2_32.lib")

namespace trinim::client {

namespace {

struct WsaBoot {
    WsaBoot() { WSADATA d{}; ::WSAStartup(MAKEWORD(2, 2), &d); }
    ~WsaBoot() { ::WSACleanup(); }
};

WsaBoot& winsock_boot() { static WsaBoot b; return b; }

SOCKET as_socket(unsigned long long v)    { return static_cast<SOCKET>(v); }
unsigned long long from_socket(SOCKET s)  { return static_cast<unsigned long long>(s); }

bool write_line(SOCKET s, const std::string& text) {
    const std::string frame = text + "\n";
    int sent = 0;
    while (sent < static_cast<int>(frame.size())) {
        const int n = ::send(s, frame.data() + sent, static_cast<int>(frame.size()) - sent, 0);
        if (n <= 0) return false;
        sent += n;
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
        // Fall back to a DNS lookup for hostname-style addresses.
        addrinfo hints{};
        hints.ai_family   = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_protocol = IPPROTO_TCP;
        addrinfo* result = nullptr;
        const auto port_str = std::to_string(port);
        if (::getaddrinfo(host.c_str(), port_str.c_str(), &hints, &result) != 0 || !result) {
            error = "resolve failed for " + host;
            ::closesocket(s); return false;
        }
        std::memcpy(&addr, result->ai_addr, sizeof(sockaddr_in));
        ::freeaddrinfo(result);
    }

    if (::connect(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        error = "connect() failed (code " + std::to_string(::WSAGetLastError()) + ")";
        ::closesocket(s); return false;
    }
    socket_ = from_socket(s);
    running_.store(true);
    return true;
}

bool Connection::send(const Json& msg) {
    if (!running_.load()) return false;
    return write_line(as_socket(socket_), msg.dump());
}

void Connection::run_blocking() {
    std::string buf;
    buf.reserve(4096);
    char chunk[4096];
    while (running_.load()) {
        const int n = ::recv(as_socket(socket_), chunk, sizeof(chunk), 0);
        if (n <= 0) break;
        buf.append(chunk, n);
        std::size_t pos = 0;
        while (true) {
            const auto nl = buf.find('\n', pos);
            if (nl == std::string::npos) break;
            const std::string line(buf.data() + pos, nl - pos);
            pos = nl + 1;
            try {
                on_event_(Json::parse(line));
            } catch (...) {
                on_event_(Json{ {"type", "parse_error"}, {"raw", line} });
            }
        }
        if (pos > 0) buf.erase(0, pos);
        if (buf.size() > 1 * 1024 * 1024) buf.clear();
    }
    running_.store(false);
}

void Connection::close() {
    if (!running_.exchange(false)) return;
    ::shutdown(as_socket(socket_), SD_BOTH);
    ::closesocket(as_socket(socket_));
}

}  // namespace trinim::client
