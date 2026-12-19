// trinim:resources:core — walks resource roots, loads each manifest through the
// metadata service, keeps an in-memory list of the ones ensured by the server config.
#include <component/icomponent.hpp>
#include <component/services.hpp>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace fs = std::filesystem;

namespace {

struct Owned {
    std::string id;
    std::string version;
    std::string folder;
    trinim::services::IResourcesCore::Entry view{};
    void publish() {
        view.id      = id.c_str();
        view.version = version.c_str();
        view.folder  = folder.c_str();
    }
};

struct ResourcesCore final : public trinim::services::IResourcesCore, public trinim::component::IComponent {
    trinim::component::ComponentContext* ctx = nullptr;
    std::vector<std::unique_ptr<Owned>> entries;

    const char* name()    const override { return "trinim:resources:core"; }
    const char* version() const override { return "0.1.0"; }

    bool initialize(trinim::component::ComponentContext* c) override {
        ctx = c;
        if (c) {
            c->put_service(trinim::services::kResourcesCore, static_cast<trinim::services::IResourcesCore*>(this));
            c->log("info", "trinim:resources:core online");
        }
        return true;
    }
    void shutdown() override { entries.clear(); }

    std::size_t discover(const char** roots, std::size_t n_roots,
                         const char** ensure, std::size_t n_ensure) override {
        entries.clear();
        auto* md = ctx ? reinterpret_cast<trinim::services::IResourceMetadata*>(
                             ctx->get_service(trinim::services::kResourcesMetadataLua)) : nullptr;
        std::unordered_set<std::string> wanted;
        for (std::size_t i = 0; i < n_ensure; ++i) if (ensure[i]) wanted.insert(ensure[i]);

        auto visit = [&](const fs::path& folder) {
            if (!fs::is_directory(folder)) return;
            const char* err = nullptr;
            auto* m = md ? md->read(folder.string().c_str(), &err) : nullptr;
            if (!m) return;
            const std::string id = m->id ? m->id : folder.filename().string();
            if (!wanted.empty() && !wanted.count(id)) return;
            auto owned = std::make_unique<Owned>();
            owned->id = id;
            owned->version = m->version ? m->version : "0.0.0";
            owned->folder  = folder.string();
            owned->publish();
            entries.push_back(std::move(owned));
        };

        std::function<void(const fs::path&)> walk = [&](const fs::path& root) {
            if (!fs::exists(root)) return;
            for (const auto& e : fs::directory_iterator(root)) {
                if (!e.is_directory()) continue;
                const auto name = e.path().filename().string();
                if (!name.empty() && name.front() == '[' && name.back() == ']') { walk(e.path()); continue; }
                visit(e.path());
            }
        };

        for (std::size_t i = 0; i < n_roots; ++i) {
            if (roots[i]) walk(fs::path(roots[i]));
        }
        std::sort(entries.begin(), entries.end(),
                  [](auto& a, auto& b) { return a->id < b->id; });
        for (auto& e : entries) e->publish();  // refresh pointers after sort moves
        return entries.size();
    }

    const Entry* at(std::size_t index) const override {
        return (index < entries.size()) ? &entries[index]->view : nullptr;
    }
    std::size_t count() const override { return entries.size(); }
};

}  // namespace

extern "C" __declspec(dllexport) trinim::component::IComponent* CreateComponent() {
    static ResourcesCore g_instance;
    return &g_instance;
}
