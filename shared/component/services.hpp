// Services exchanged between components, keyed by stable names in the context's
// registry. Each component that produces a service defines a POD interface struct here
// so consumers can include this one header to get all of them.
#pragma once

#include <cstddef>
#include <cstdint>

namespace trinim::services {

// -- net:base ---------------------------------------------------------------
// Winsock boot + simple socket helpers. First to load, last to unload.
constexpr const char* kNetBase = "net:base";
struct INetBase {
    virtual ~INetBase() = default;
    virtual bool ensure_initialised() = 0;   // idempotent WSAStartup wrapper
};

// -- net:packet -------------------------------------------------------------
// Line-delimited JSON framing. Stateless helpers.
constexpr const char* kNetPacket = "net:packet";
struct INetPacket {
    virtual ~INetPacket() = default;
    // Scan `buf` for complete frames (lines). Returns number of bytes consumed from
    // the head. For each frame, calls `on_frame(line, len)`.
    using FrameCallback = void (*)(void* user, const char* line, std::size_t len);
    virtual std::size_t drain_frames(const char* buf, std::size_t n,
                                     FrameCallback on_frame, void* user,
                                     std::size_t frame_cap) = 0;
};

// -- net:tcp-server ---------------------------------------------------------
// TCP listener owned by the server.
constexpr const char* kNetTcpServer = "net:tcp-server";
struct INetTcpServer {
    virtual ~INetTcpServer() = default;
    using SessionHandler = void (*)(void* user, std::uint32_t session_id,
                                    const char* peer_address, const char* line, std::size_t len);
    using LifecycleHandler = void (*)(void* user, std::uint32_t session_id, const char* event);
    virtual bool bind(const char* host, std::uint16_t port, const char** error_out) = 0;
    virtual void start(const char* hostname, int max_clients,
                       SessionHandler on_line, LifecycleHandler on_lifecycle, void* user) = 0;
    virtual bool send_to(std::uint32_t session_id, const char* line, std::size_t len) = 0;
    virtual void broadcast(const char* line, std::size_t len, std::uint32_t except = 0) = 0;
    virtual void stop() = 0;
    virtual std::size_t active_sessions() const = 0;
};

// -- trinim:resources:metadata:lua -----------------------------------------
// fxmanifest.lua parser.
constexpr const char* kResourcesMetadataLua = "trinim:resources:metadata:lua";
struct IResourceMetadata {
    virtual ~IResourceMetadata() = default;
    struct Manifest {
        const char* id;
        const char* version;
        const char* description;
        const char** server_scripts; std::size_t n_server_scripts;
        const char** permissions;    std::size_t n_permissions;
        const char*  config_file;
    };
    // Reads <folder>/fxmanifest.lua (or __resource.lua, or resource.toml). Returns a
    // pointer whose lifetime is managed by this service; invalidated at shutdown.
    virtual const Manifest* read(const char* folder_abs_path, const char** error_out) = 0;
};

// -- trinim:resources:core --------------------------------------------------
// Walks resource roots, filters by server.cfg's `ensure` list.
constexpr const char* kResourcesCore = "trinim:resources:core";
struct IResourcesCore {
    virtual ~IResourcesCore() = default;
    struct Entry {
        const char* id;
        const char* version;
        const char* folder;
    };
    virtual std::size_t discover(const char** roots, std::size_t n_roots,
                                 const char** ensure, std::size_t n_ensure) = 0;
    virtual const Entry* at(std::size_t index) const = 0;
    virtual std::size_t  count() const = 0;
};

// -- trinim:server:main ----------------------------------------------------
// Entry orchestrator. The loader calls run_cfg after all components initialise.
constexpr const char* kServerMain = "trinim:server:main";
struct IServerMain {
    virtual ~IServerMain() = default;
    virtual int run_cfg(const char* cfg_path_abs) = 0;
    virtual void request_stop() = 0;
};

}  // namespace trinim::services
