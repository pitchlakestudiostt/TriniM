#include "pipe_client.hpp"

#include <windows.h>

#include <chrono>
#include <sstream>
#include <thread>

namespace trinim::client {

namespace {

constexpr std::size_t kMaxFrame   = 64  * 1024;
constexpr std::size_t kMaxBuffer  = 256 * 1024;

HANDLE             as_handle(unsigned long long v) { return reinterpret_cast<HANDLE>(v); }
unsigned long long from_handle(HANDLE h)           { return reinterpret_cast<unsigned long long>(h); }

std::string pipe_name(unsigned long pid) {
    std::ostringstream o;
    o << R"(\\.\pipe\trinim-hook.)" << pid;
    return o.str();
}

}  // namespace

HookBridge::HookBridge(EventFn on_event) : on_event_(std::move(on_event)) {}
HookBridge::~HookBridge() { close(); }

bool HookBridge::connect(unsigned long game_pid, unsigned retry_ms, std::string& error) {
    const std::string name = pipe_name(game_pid);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(retry_ms);

    for (;;) {
        HANDLE h = ::CreateFileA(
            name.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            0, nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            pipe_ = from_handle(h);
            stopped_.store(false, std::memory_order_release);
            return true;
        }
        const DWORD err = ::GetLastError();
        if (err == ERROR_PIPE_BUSY) {
            // Someone's already attached — wait briefly and retry.
            ::WaitNamedPipeA(name.c_str(), 2000);
        } else if (err == ERROR_FILE_NOT_FOUND) {
            // Hook not ready yet. Short sleep; retry.
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        } else {
            error = "CreateFile failed for " + name + " (code " + std::to_string(err) + ")";
            return false;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            error = "hook never came up: " + name;
            return false;
        }
    }
}

bool HookBridge::send(const Json& msg) {
    if (stopped()) return false;
    const std::string frame = msg.dump() + "\n";
    std::lock_guard lk(send_mu_);
    if (stopped()) return false;
    HANDLE h = as_handle(pipe_);
    DWORD sent = 0;
    for (DWORD total = 0; total < frame.size(); ) {
        if (!::WriteFile(h, frame.data() + total, static_cast<DWORD>(frame.size()) - total, &sent, nullptr) || sent == 0) {
            mark_stopped();
            return false;
        }
        total += sent;
    }
    return true;
}

void HookBridge::run_blocking() {
    HANDLE h = as_handle(pipe_);
    std::string buf;
    buf.reserve(4096);
    char chunk[4096];

    while (!stopped()) {
        DWORD got = 0;
        if (!::ReadFile(h, chunk, sizeof(chunk), &got, nullptr) || got == 0) break;
        buf.append(chunk, got);
        if (buf.size() > kMaxBuffer) {
            on_event_(Json{ {"type", "hook.parse_error"}, {"reason", "buffer_overrun"} });
            break;
        }
        std::size_t pos = 0;
        while (true) {
            const auto nl = buf.find('\n', pos);
            if (nl == std::string::npos) break;
            const auto len = nl - pos;
            if (len > kMaxFrame) { pos = nl + 1; continue; }
            const std::string line(buf.data() + pos, len);
            pos = nl + 1;
            try {
                on_event_(Json::parse(line));
            } catch (...) {
                on_event_(Json{ {"type", "hook.parse_error"}, {"raw", line} });
            }
        }
        if (pos > 0) buf.erase(0, pos);
    }
    mark_stopped();
}

void HookBridge::close() {
    if (stopped()) return;
    HANDLE h;
    {
        std::lock_guard lk(send_mu_);
        h = as_handle(pipe_);
        pipe_ = 0;
    }
    if (h && h != INVALID_HANDLE_VALUE) {
        ::CancelIoEx(h, nullptr);
        ::CloseHandle(h);
    }
    mark_stopped();
}

bool HookBridge::wait_for_stop(unsigned ms) {
    std::unique_lock lk(stop_mu_);
    return stop_cv_.wait_for(lk, std::chrono::milliseconds(ms), [this]{ return stopped(); });
}

void HookBridge::mark_stopped() {
    if (!stopped_.exchange(true, std::memory_order_acq_rel)) {
        std::lock_guard lk(stop_mu_);
        stop_cv_.notify_all();
    }
}

}  // namespace trinim::client
