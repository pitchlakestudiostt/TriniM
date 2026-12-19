// One-line stub component for subsystems that aren't implemented yet.
//
// A stub DLL compiles like this:
//
//     #include <component/stub.hpp>
//     TRINIM_STUB_COMPONENT("trinim:server:monitor", "0.1.0-stub")
//
// Produces a working IComponent that logs its arrival through the context and otherwise
// does nothing. Lets us ship a loader + components.json identical to FXServer's topology
// while real logic lands component-by-component.
#pragma once

#include "icomponent.hpp"

#include <cstring>

#define TRINIM_STUB_COMPONENT(COMPONENT_NAME, COMPONENT_VERSION)                             \
  namespace {                                                                                \
  struct TrinimStub final : public ::trinim::component::IComponent {                         \
      const char* name()    const override { return COMPONENT_NAME; }                        \
      const char* version() const override { return COMPONENT_VERSION; }                     \
      bool initialize(::trinim::component::ComponentContext* ctx) override {                 \
          if (ctx) ctx->log("info", "component " COMPONENT_NAME " v" COMPONENT_VERSION " online (stub)"); \
          return true;                                                                        \
      }                                                                                       \
      void shutdown() override {}                                                            \
  };                                                                                          \
  }                                                                                           \
  extern "C" __declspec(dllexport) ::trinim::component::IComponent* CreateComponent() {      \
      static TrinimStub g_instance;                                                           \
      return &g_instance;                                                                     \
  }
