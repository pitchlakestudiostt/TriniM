// net:packet — line-delimited framing helpers. Stateless; callers own the buffer.
#include <component/icomponent.hpp>
#include <component/services.hpp>

#include <cstring>

namespace {

struct NetPacket final : public trinim::services::INetPacket, public trinim::component::IComponent {
    const char* name()    const override { return "net:packet"; }
    const char* version() const override { return "0.1.0"; }

    bool initialize(trinim::component::ComponentContext* ctx) override {
        if (ctx) {
            ctx->put_service(trinim::services::kNetPacket, static_cast<trinim::services::INetPacket*>(this));
            ctx->log("info", "net:packet online");
        }
        return true;
    }
    void shutdown() override {}

    std::size_t drain_frames(const char* buf, std::size_t n,
                             FrameCallback on_frame, void* user,
                             std::size_t frame_cap) override {
        std::size_t pos = 0;
        while (pos < n) {
            const void* found = std::memchr(buf + pos, '\n', n - pos);
            if (!found) break;
            const auto nl  = static_cast<std::size_t>(static_cast<const char*>(found) - buf);
            const auto len = nl - pos;
            if (len > frame_cap) { pos = nl + 1; continue; }
            if (on_frame) on_frame(user, buf + pos, len);
            pos = nl + 1;
        }
        return pos;
    }
};

}  // namespace

extern "C" __declspec(dllexport) trinim::component::IComponent* CreateComponent() {
    static NetPacket g_instance;
    return &g_instance;
}
