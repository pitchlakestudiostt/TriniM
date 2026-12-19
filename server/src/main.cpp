// trinim-server.exe — the component loader. Everything real happens inside the DLLs
// listed in components.json; this binary just walks the list, LoadLibrary()s each,
// initializes in order, then hands control to trinim:server:main.
//
// Shape matches FXServer's bootstrap:
//
//     exe → read components.json → LoadLibrary each → CreateComponent → initialize
//     → find trinim:server:main service → run_cfg(server.cfg) → block until stop
//     → shutdown components in reverse → unload

#include <component/icomponent.hpp>
#include <component/services.hpp>

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#  include <windows.h>
#endif

namespace fs = std::filesystem;
using Json   = nlohmann::json;

namespace {

bool launched_from_explorer() {
#ifdef _WIN32
    DWORD list[2] = {};
    return GetConsoleProcessList(list, 2) == 1;
#else
    return false;
#endif
}

void pause_for_user() {
    if (!launched_from_explorer()) return;
    std::cerr << "\nPress Enter to close this window...";
    std::cin.get();
}

std::atomic<bool> g_running { true };

#ifdef _WIN32
BOOL WINAPI console_ctrl(DWORD c) {
    if (c == CTRL_C_EVENT || c == CTRL_BREAK_EVENT || c == CTRL_CLOSE_EVENT) {
        g_running.store(false);
        return TRUE;
    }
    return FALSE;
}
#endif

struct LoaderContext final : public trinim::component::ComponentContext {
    std::unordered_map<std::string, void*> services;
    std::vector<std::string>                args;
    std::string                              exe_dir_;

    void* get_service(const char* n) override {
        if (!n) return nullptr;
        const auto it = services.find(n);
        return it == services.end() ? nullptr : it->second;
    }
    void put_service(const char* n, void* svc) override {
        if (n) services[n] = svc;
    }
    void log(const char* level, const char* message) override {
        std::cout << (level ? level : "info") << "  " << (message ? message : "") << "\n" << std::flush;
    }
    int           argc() const override { return static_cast<int>(args.size()); }
    const char*   argv(int i) const override {
        return (i >= 0 && i < static_cast<int>(args.size())) ? args[i].c_str() : nullptr;
    }
    const char*   exe_dir() const override { return exe_dir_.c_str(); }
};

// Converts a canonical component name ("trinim:server:main") into its DLL file name
// ("trinim.server.main.dll"). CMake uses the dotted form for target names on disk.
std::string dll_name(const std::string& canonical) {
    std::string out;
    out.reserve(canonical.size() + 4);
    for (const char c : canonical) out.push_back(c == ':' ? '.' : c);
    out += ".dll";
    return out;
}

std::string absolute_exe_dir() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH] = {};
    const DWORD n = ::GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (!n) return ".";
    fs::path p(buf);
    return p.parent_path().string();
#else
    return fs::current_path().string();
#endif
}

struct LoadedComponent {
    std::string               name;   // canonical
    HMODULE                   module = nullptr;
    trinim::component::IComponent* instance = nullptr;
};

int usage() {
    std::cerr <<
R"(trinim-server — component loader for a TriniM dedicated server.

Usage:
    trinim-server +exec server.cfg

Reads components.json next to the exe, loads every component, then hands
server.cfg to trinim:server:main.
)";
    pause_for_user();
    return 2;
}

}  // namespace

int main(int argc, char** argv) {
    struct PauseGuard { ~PauseGuard() { pause_for_user(); } } pause_guard;

    // Unbuffered stdout so logs survive a hard kill in tests.
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);

    if (argc < 2) return usage();

    // Only mode: +exec <path>
    std::string cfg_arg;
    for (int i = 1; i < argc - 1; ++i) {
        if (std::strcmp(argv[i], "+exec") == 0) { cfg_arg = argv[i + 1]; break; }
    }
    if (cfg_arg.empty()) return usage();

    const std::string exe_dir  = absolute_exe_dir();
    const fs::path    cfg_path = fs::path(cfg_arg).is_absolute() ? fs::path(cfg_arg) : (fs::current_path() / cfg_arg);

    // components.json is read from (in order): next to cfg, next to exe.
    fs::path components_path = cfg_path.parent_path() / "components.json";
    if (!fs::exists(components_path)) components_path = fs::path(exe_dir) / "components.json";
    if (!fs::exists(components_path)) {
        std::cerr << "components.json not found beside server.cfg or trinim-server.exe\n";
        return 1;
    }

    std::vector<std::string> component_list;
    try {
        std::ifstream f(components_path);
        Json j; f >> j;
        if (!j.is_array()) throw std::runtime_error("components.json must be a JSON array");
        for (const auto& e : j) {
            if (e.is_string()) component_list.push_back(e.get<std::string>());
        }
    } catch (const std::exception& e) {
        std::cerr << "components.json parse error: " << e.what() << "\n";
        return 1;
    }

    LoaderContext ctx;
    ctx.exe_dir_ = exe_dir;
    for (int i = 1; i < argc; ++i) ctx.args.emplace_back(argv[i]);

    std::cout << "----------------------------------------\n"
              << " TriniM server loader                   \n"
              << " components: " << component_list.size() << "   dir: " << exe_dir << "\n"
              << "----------------------------------------\n";

#ifdef _WIN32
    ::SetConsoleCtrlHandler(console_ctrl, TRUE);
#endif

    std::vector<LoadedComponent> loaded;
    loaded.reserve(component_list.size());

    // -- load phase --
    for (const auto& canonical : component_list) {
        const std::string dll = dll_name(canonical);
        const auto fullpath   = fs::path(exe_dir) / dll;
        HMODULE module        = ::LoadLibraryW(fullpath.wstring().c_str());
        if (!module) {
            std::cerr << "warn   component '" << canonical << "' not loadable at "
                      << fullpath.string() << " (code " << ::GetLastError() << ")\n";
            continue;
        }
        auto create = reinterpret_cast<trinim::component::CreateComponentFn>(
            ::GetProcAddress(module, "CreateComponent"));
        if (!create) {
            std::cerr << "warn   '" << canonical << "' has no CreateComponent export\n";
            ::FreeLibrary(module);
            continue;
        }
        trinim::component::IComponent* inst = create();
        if (!inst) {
            std::cerr << "warn   '" << canonical << "' CreateComponent returned null\n";
            ::FreeLibrary(module);
            continue;
        }
        if (!inst->initialize(&ctx)) {
            std::cerr << "error  '" << canonical << "' initialize() failed\n";
            ::FreeLibrary(module);
            return 1;
        }
        loaded.push_back({canonical, module, inst});
    }

    // -- run phase --
    auto* main_svc = reinterpret_cast<trinim::services::IServerMain*>(
        ctx.get_service(trinim::services::kServerMain));
    int rc = 0;
    if (!main_svc) {
        std::cerr << "error  trinim:server:main is missing — nothing to run\n";
        rc = 1;
    } else {
        rc = main_svc->run_cfg(cfg_path.string().c_str());
    }

    // -- shutdown phase (reverse order) --
    for (auto it = loaded.rbegin(); it != loaded.rend(); ++it) {
        if (it->instance) it->instance->shutdown();
    }
    for (auto it = loaded.rbegin(); it != loaded.rend(); ++it) {
        if (it->module) ::FreeLibrary(it->module);
    }

    return rc;
}
