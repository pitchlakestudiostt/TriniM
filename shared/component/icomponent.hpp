// Component ABI for TriniM.
//
// A component is a DLL that exports one entry point:
//
//     extern "C" __declspec(dllexport) trinim::component::IComponent* CreateComponent();
//
// `trinim-server.exe` reads components.json beside itself, LoadLibrary()s each name,
// GetProcAddress("CreateComponent"), takes ownership of the returned IComponent, and
// calls initialize(&ctx) in list order. Shutdown runs in reverse.
//
// The ABI is intentionally narrow: const char* strings, void* services, no STL types
// crossing DLL boundaries. Services are the inter-component contract — each real
// subsystem defines its own interface struct in a shared header and registers it in
// the ComponentContext under a well-known string name.
#pragma once

#include <cstdint>

namespace trinim::component {

struct ComponentContext;

struct IComponent {
    virtual ~IComponent() = default;

    // Stable identifier, matches the components.json entry (e.g. "net:tcp-server").
    virtual const char* name()    const = 0;
    virtual const char* version() const = 0;

    // True to continue loading the rest of the list; false means abort.
    // The implementation may put/get services on `ctx`.
    virtual bool initialize(ComponentContext* ctx) = 0;

    // Called in reverse-load order. Implementations drop their registered services.
    virtual void shutdown() = 0;
};

// How components find each other. Simple string-keyed registry — no versioning yet.
// `get_service` returns nullptr if the name isn't registered; callers must check.
struct ComponentContext {
    virtual ~ComponentContext() = default;

    virtual void* get_service(const char* name) = 0;
    virtual void  put_service(const char* name, void* service) = 0;
    virtual void  log(const char* level, const char* message) = 0;

    // Command-line + config access for components that need it.
    // argv/argc exclude the exe path itself.
    virtual int           argc() const = 0;
    virtual const char*   argv(int index) const = 0;
    virtual const char*   exe_dir() const = 0;   // absolute path to trinim-server.exe's directory
};

using CreateComponentFn = IComponent* (*)();

}  // namespace trinim::component
