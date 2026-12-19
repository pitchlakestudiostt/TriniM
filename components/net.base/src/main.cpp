// net:base — Winsock init/shutdown wrapped as a service. First in components.json,
// last to shutdown. Everyone that does sockets grabs this before touching WSA.
#include <component/icomponent.hpp>
#include <component/services.hpp>

#include <winsock2.h>
#pragma comment(lib, "Ws2_32.lib")

#include <atomic>

namespace {

struct NetBase final : public trinim::services::INetBase, public trinim::component::IComponent {
    std::atomic<bool> initialised { false };

    // IComponent
    const char* name()    const override { return "net:base"; }
    const char* version() const override { return "0.1.0"; }

    bool initialize(trinim::component::ComponentContext* ctx) override {
        ensure_initialised();
        if (ctx) {
            ctx->put_service(trinim::services::kNetBase, static_cast<trinim::services::INetBase*>(this));
            ctx->log("info", "net:base online (WSA 2.2)");
        }
        return true;
    }

    void shutdown() override {
        if (initialised.exchange(false)) ::WSACleanup();
    }

    // INetBase
    bool ensure_initialised() override {
        if (initialised.load()) return true;
        WSADATA d{};
        const int r = ::WSAStartup(MAKEWORD(2, 2), &d);
        if (r != 0) return false;
        initialised.store(true);
        return true;
    }
};

}  // namespace

extern "C" __declspec(dllexport) trinim::component::IComponent* CreateComponent() {
    static NetBase g_instance;
    return &g_instance;
}
