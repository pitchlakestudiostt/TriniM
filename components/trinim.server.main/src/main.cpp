// trinim:server:main — the orchestrator. Once all components initialise, the loader
// calls run_cfg("<path>/server.cfg"). We parse it, bind endpoints via net:tcp-server,
// walk resources via trinim:resources:core, and run the accept loop until stopped.
#include <component/icomponent.hpp>
#include <component/services.hpp>

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

#include "cfg.hpp"

#ifdef _WIN32
#  include <windows.h>
#endif

namespace fs = std::filesystem;

namespace {

using Json = nlohmann::json;

// Session bookkeeping that the server-main maintains on top of the raw TCP sessions.
struct SessionState {
    std::string display_name;
};

struct ServerMain final : public trinim::services::IServerMain, public trinim::component::IComponent {
    trinim::component::ComponentContext* ctx = nullptr;
    std::atomic<bool> stop_flag { false };

    std::mutex sess_mu;
    std::unordered_map<std::uint32_t, SessionState> sess;
    std::string hostname;
    int max_clients = 32;

    const char* name()    const override { return "trinim:server:main"; }
    const char* version() const override { return "0.1.0"; }

    bool initialize(trinim::component::ComponentContext* c) override {
        ctx = c;
        if (c) {
            c->put_service(trinim::services::kServerMain, static_cast<trinim::services::IServerMain*>(this));
            c->log("info", "trinim:server:main online");
        }
        return true;
    }
    void shutdown() override { request_stop(); }

    void request_stop() override { stop_flag.store(true); }

    int run_cfg(const char* cfg_path_abs) override {
        if (!ctx) return 2;
        if (!cfg_path_abs || !*cfg_path_abs) { ctx->log("error", "no cfg path"); return 2; }

        trinim::server::ServerCfg cfg;
        try { cfg = trinim::server::load_server_cfg(cfg_path_abs); }
        catch (const std::exception& e) { ctx->log("error", (std::string("cfg: ") + e.what()).c_str()); return 1; }

        hostname    = cfg.sv_hostname;
        max_clients = cfg.sv_maxclients;
        cfg_game    = cfg.sv_gameName;
        cfg_description = cfg.sv_projectDesc;
        {
            const auto it = cfg.sets_vars.find("mode");
            if (it != cfg.sets_vars.end()) cfg_mode = it->second;
        }

        ctx->log("info", (std::string("hostname: ") + hostname).c_str());
        ctx->log("info", (std::string("game    : ") + cfg.sv_gameName).c_str());
        ctx->log("info", (std::string("capacity: ") + std::to_string(max_clients)).c_str());

        // ---- resources -------------------------------------------------------
        const fs::path base = cfg.source.parent_path();
        const std::string roots[2] = {
            (base / "resources").string(),
            (base / "trinim" / "system_resources").string(),
        };
        const char* roots_c[2] = { roots[0].c_str(), roots[1].c_str() };
        std::vector<std::string> ensure_owned(cfg.start_resources.begin(), cfg.start_resources.end());
        std::vector<const char*> ensure_c;
        for (auto& s : ensure_owned) ensure_c.push_back(s.c_str());

        auto* res = reinterpret_cast<trinim::services::IResourcesCore*>(
            ctx->get_service(trinim::services::kResourcesCore));
        if (res) {
            const auto n = res->discover(roots_c, 2, ensure_c.data(), ensure_c.size());
            ctx->log("info", (std::string("resources: ") + std::to_string(n)).c_str());
            for (std::size_t i = 0; i < n; ++i) {
                auto* e = res->at(i);
                if (!e) continue;
                ctx->log("info", (std::string("  - ") + e->id + "  v" + e->version).c_str());
            }
        }

        // ---- networking ------------------------------------------------------
        auto* tcp = reinterpret_cast<trinim::services::INetTcpServer*>(
            ctx->get_service(trinim::services::kNetTcpServer));
        if (!tcp) { ctx->log("error", "net:tcp-server service not loaded"); return 1; }

        int bound = 0;
        for (const auto& ep : cfg.endpoints) {
            if (ep.proto != "tcp") continue;
            const char* err = nullptr;
            if (tcp->bind(ep.host.c_str(), ep.port, &err)) ++bound;
            else ctx->log("error", (std::string("bind ") + ep.host + ":" + std::to_string(ep.port) +
                                    " failed: " + (err ? err : "?")).c_str());
        }
        if (bound == 0) {
            ctx->log("error", "no TCP endpoints bound — add endpoint_add_tcp to server.cfg");
            return 1;
        }

        tcp->start(hostname.c_str(), max_clients,
                   &ServerMain::on_line_static, &ServerMain::on_lifecycle_static, this);

        ctx->log("info", "server up — press Ctrl+C to stop");
        while (!stop_flag.load()) std::this_thread::sleep_for(std::chrono::milliseconds(200));

        ctx->log("info", "shutting down...");
        tcp->stop();
        return 0;
    }

    static void on_line_static(void* user, std::uint32_t id,
                               const char* peer, const char* line, std::size_t len) {
        static_cast<ServerMain*>(user)->on_line(id, peer, line, len);
    }
    static void on_lifecycle_static(void* user, std::uint32_t id, const char* event) {
        static_cast<ServerMain*>(user)->on_lifecycle(id, event);
    }

    void on_lifecycle(std::uint32_t id, const char* event) {
        if (!event) return;
        if (std::strcmp(event, "connected") == 0) {
            {
                std::lock_guard lk(sess_mu);
                sess[id] = {};
            }
            auto* tcp = reinterpret_cast<trinim::services::INetTcpServer*>(
                ctx->get_service(trinim::services::kNetTcpServer));
            if (!tcp) return;
            // welcome carries enough for a one-shot status probe from the launcher: the
            // launcher connects, reads this line, disconnects — no handshake required.
            const Json welcome = status_frame("welcome", id);
            const auto s = welcome.dump();
            tcp->send_to(id, s.data(), s.size());
            ctx->log("info", (std::string("session ") + std::to_string(id) + " up").c_str());
        } else if (std::strcmp(event, "disconnected") == 0) {
            std::lock_guard lk(sess_mu);
            sess.erase(id);
            ctx->log("info", (std::string("session ") + std::to_string(id) + " gone").c_str());
        }
    }

    // Shared shape for welcome + explicit status requests. Pre-auth so the launcher's
    // browser can probe without any credential.
    Json status_frame(const char* type, std::uint32_t session_id) {
        std::size_t players = 0;
        { std::lock_guard lk(sess_mu); players = sess.size(); }
        return Json{
            {"type", type},
            {"session",  session_id},
            {"hostname", hostname},
            {"capacity", max_clients},
            {"players",  players},
            {"mode",     cfg_mode},
            {"game",     cfg_game},
            {"description", cfg_description},
            {"protocol", "trinim/0.1"},
        };
    }

    std::string cfg_mode = "freeroam";
    std::string cfg_game = "larp";
    std::string cfg_description;

    void on_line(std::uint32_t id, const char* /*peer*/, const char* line, std::size_t len) {
        auto* tcp = reinterpret_cast<trinim::services::INetTcpServer*>(
            ctx->get_service(trinim::services::kNetTcpServer));
        if (!tcp) return;
        Json msg;
        try { msg = Json::parse(line, line + len); }
        catch (...) { static constexpr char kBad[] = R"({"type":"error","reason":"bad_json"})"; tcp->send_to(id, kBad, sizeof(kBad) - 1); return; }
        const std::string type = msg.value("type", "");

        if (type == "ping") {
            const Json pong = { {"type", "pong"}, {"players", sess.size()}, {"capacity", max_clients} };
            const auto s = pong.dump();
            tcp->send_to(id, s.data(), s.size());
        } else if (type == "status") {
            const Json out = status_frame("status.info", id);
            const auto s = out.dump();
            tcp->send_to(id, s.data(), s.size());
        } else if (type == "hello") {
            const auto nm = msg.value("name", "");
            {
                std::lock_guard lk(sess_mu);
                sess[id].display_name = nm;
            }
            const Json ack = { {"type", "session.authenticated"}, {"session", id}, {"display_name", nm} };
            const auto s = ack.dump();
            tcp->send_to(id, s.data(), s.size());
        } else if (type == "chat.say") {
            auto text = msg.value("text", "");
            if (text.empty() || text.size() > 400) return;
            std::string from;
            {
                std::lock_guard lk(sess_mu);
                const auto it = sess.find(id);
                from = (it != sess.end() && !it->second.display_name.empty())
                     ? it->second.display_name : ("Player " + std::to_string(id));
            }
            const Json out = { {"type", "chat.line"}, {"from", from}, {"text", text} };
            const auto s = out.dump();
            tcp->broadcast(s.data(), s.size(), 0);
        } else if (type == "quit") {
            static constexpr char kBye[] = R"({"type":"bye"})";
            tcp->send_to(id, kBye, sizeof(kBye) - 1);
        }
    }
};

}  // namespace

extern "C" __declspec(dllexport) trinim::component::IComponent* CreateComponent() {
    static ServerMain g_instance;
    return &g_instance;
}
