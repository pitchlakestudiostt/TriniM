#include "pipe_server.hpp"
#include "game_bridge.hpp"

#include <nlohmann/json.hpp>

#include <string>
#include <sstream>

namespace trinim::hook {

using Json = nlohmann::json;

namespace {

constexpr std::size_t kMaxFrameBytes  = 64  * 1024;
constexpr std::size_t kMaxBufferBytes = 256 * 1024;

std::string pipe_name() {
    std::ostringstream o;
    o << R"(\\.\pipe\trinim-hook.)" << GetCurrentProcessId();
    return o.str();
}

// Writes `line + "\n"` with overlapped I/O, bailing if cancel is signalled.
bool write_line_overlapped(HANDLE pipe, HANDLE cancel_event, const std::string& line) {
    const std::string frame = line + "\n";
    OVERLAPPED ov{};
    ov.hEvent = ::CreateEventA(nullptr, TRUE, FALSE, nullptr);
    if (!ov.hEvent) return false;
    DWORD written = 0;
    const BOOL rc = ::WriteFile(pipe, frame.data(), static_cast<DWORD>(frame.size()), &written, &ov);
    bool ok = false;
    if (rc) {
        ok = (written == frame.size());
    } else {
        const DWORD err = ::GetLastError();
        if (err != ERROR_IO_PENDING) { ok = false; }
        else {
            HANDLE waits[2] = { ov.hEvent, cancel_event };
            const DWORD wr = ::WaitForMultipleObjects(2, waits, FALSE, INFINITE);
            if (wr == WAIT_OBJECT_0) {
                DWORD got = 0;
                ok = ::GetOverlappedResult(pipe, &ov, &got, FALSE) && got == frame.size();
            } else {
                ::CancelIoEx(pipe, &ov);
                DWORD got = 0;
                ::GetOverlappedResult(pipe, &ov, &got, TRUE);   // drain
                ok = false;
            }
        }
    }
    ::CloseHandle(ov.hEvent);
    return ok;
}

}  // namespace

PipeServer::PipeServer() {
    cancel_event_ = ::CreateEventA(nullptr, TRUE, FALSE, nullptr);  // manual-reset
}

PipeServer::~PipeServer() {
    request_stop();
    if (cancel_event_) { ::CloseHandle(cancel_event_); cancel_event_ = nullptr; }
}

void PipeServer::request_stop() {
    if (cancel_event_) ::SetEvent(cancel_event_);
}

HANDLE PipeServer::wait_for_either(HANDLE pipe_event, DWORD timeout_ms) {
    HANDLE waits[2] = { pipe_event, cancel_event_ };
    const DWORD wr = ::WaitForMultipleObjects(2, waits, FALSE, timeout_ms);
    if (wr == WAIT_OBJECT_0)     return pipe_event;
    if (wr == WAIT_OBJECT_0 + 1) return cancel_event_;
    return nullptr;
}

void PipeServer::run(GameBridge& bridge) {
    if (!cancel_event_) return;
    const std::string name = pipe_name();

    while (::WaitForSingleObject(cancel_event_, 0) == WAIT_TIMEOUT) {
        HANDLE pipe = ::CreateNamedPipeA(
            name.c_str(),
            PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            1,
            8 * 1024, 8 * 1024,
            1000,
            nullptr);
        if (pipe == INVALID_HANDLE_VALUE) {
            // Back off; still check cancel every tick.
            if (::WaitForSingleObject(cancel_event_, 250) == WAIT_OBJECT_0) break;
            continue;
        }

        OVERLAPPED ov{};
        ov.hEvent = ::CreateEventA(nullptr, TRUE, FALSE, nullptr);
        if (!ov.hEvent) { ::CloseHandle(pipe); continue; }

        bool connected = false;
        const BOOL rc = ::ConnectNamedPipe(pipe, &ov);
        const DWORD err = ::GetLastError();

        if (rc) {
            connected = true;
        } else if (err == ERROR_PIPE_CONNECTED) {
            connected = true;
        } else if (err == ERROR_IO_PENDING) {
            HANDLE which = wait_for_either(ov.hEvent, INFINITE);
            if (which == ov.hEvent) {
                DWORD got = 0;
                connected = ::GetOverlappedResult(pipe, &ov, &got, FALSE) != 0;
            } else {
                // cancel event — bail; drain overlapped before close
                ::CancelIoEx(pipe, &ov);
                DWORD got = 0;
                ::GetOverlappedResult(pipe, &ov, &got, TRUE);
                ::CloseHandle(ov.hEvent);
                ::CloseHandle(pipe);
                break;
            }
        }

        ::CloseHandle(ov.hEvent);

        if (connected) {
            serve_one(pipe, bridge);
            ::DisconnectNamedPipe(pipe);
        }
        ::CloseHandle(pipe);
    }
}

void PipeServer::serve_one(HANDLE pipe, GameBridge& bridge) {
    Json hello = {
        { "type", "hook.hello" },
        { "pid", static_cast<unsigned long>(::GetCurrentProcessId()) },
        { "version", "0.1.0" },
        { "game", bridge.game_fingerprint() },
    };
    if (!write_line_overlapped(pipe, cancel_event_, hello.dump())) return;

    std::string buf;
    buf.reserve(4096);
    char chunk[4096];

    while (::WaitForSingleObject(cancel_event_, 0) == WAIT_TIMEOUT) {
        OVERLAPPED ov{};
        ov.hEvent = ::CreateEventA(nullptr, TRUE, FALSE, nullptr);
        if (!ov.hEvent) return;

        DWORD got = 0;
        const BOOL rc = ::ReadFile(pipe, chunk, sizeof(chunk), &got, &ov);
        bool have_data = false;
        if (rc) {
            have_data = got > 0;
        } else {
            const DWORD err = ::GetLastError();
            if (err == ERROR_IO_PENDING) {
                HANDLE which = wait_for_either(ov.hEvent, INFINITE);
                if (which == ov.hEvent) {
                    have_data = ::GetOverlappedResult(pipe, &ov, &got, FALSE) && got > 0;
                } else {
                    ::CancelIoEx(pipe, &ov);
                    ::GetOverlappedResult(pipe, &ov, &got, TRUE);
                    ::CloseHandle(ov.hEvent);
                    return;
                }
            } else {
                ::CloseHandle(ov.hEvent);
                return;
            }
        }
        ::CloseHandle(ov.hEvent);
        if (!have_data) return;

        buf.append(chunk, got);
        if (buf.size() > kMaxBufferBytes) return;

        std::size_t pos = 0;
        while (true) {
            const auto nl = buf.find('\n', pos);
            if (nl == std::string::npos) break;
            const auto len = nl - pos;
            if (len > kMaxFrameBytes) { pos = nl + 1; continue; }
            dispatch(buf.data() + pos, len, bridge, pipe);
            pos = nl + 1;
        }
        if (pos > 0) buf.erase(0, pos);
    }
}

void PipeServer::dispatch(const char* data, std::size_t len, GameBridge& bridge, HANDLE pipe) {
    Json request;
    try { request = Json::parse(data, data + len); }
    catch (...) { return; }

    const auto id     = request.value("id", Json(nullptr));
    const auto method = request.value("method", std::string{});
    const auto args   = request.value("args", Json::object());

    Json reply;
    reply["id"] = id;

    try {
        if (method == "ping") {
            reply["result"] = Json::object({ {"pong", true} });
        } else if (method == "game.frame") {
            reply["result"] = bridge.frame_counter();
        } else if (method == "game.info") {
            reply["result"] = bridge.game_info();
        } else if (method == "game.d3d_info") {
            reply["result"] = bridge.d3d_info();
        } else if (method == "game.draw_text") {
            bridge.draw_text(
                args.value("text", std::string{}),
                args.value("x", 0.5f),
                args.value("y", 0.5f));
            reply["result"] = true;
        } else if (method == "game.native") {
            reply["result"] = bridge.call_native(
                args.value("hash", static_cast<std::uint64_t>(0)),
                args.value("args", Json::array()));
        } else {
            reply["error"] = "unknown method: " + method;
        }
    } catch (const std::exception& e) {
        reply["error"] = e.what();
    }

    write_line_overlapped(pipe, cancel_event_, reply.dump());
}

}  // namespace trinim::hook
