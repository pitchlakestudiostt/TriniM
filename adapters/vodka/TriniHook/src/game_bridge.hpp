// Wraps whatever we can do inside the running game process. The first version has no real
// hooks — it reports a fingerprint of the host and refuses native calls until the pattern
// scan lands in a follow-up. Named this way so the dispatcher stays shape-stable when we
// start hooking real functions.
#pragma once

#include <nlohmann/json.hpp>

#include <atomic>
#include <string>

namespace trinim::hook {

class GameBridge {
public:
  void initialize();
  nlohmann::json game_fingerprint() const;
  std::uint64_t  frame_counter() const { return frame_.load(std::memory_order_relaxed); }
  void           on_frame() { frame_.fetch_add(1, std::memory_order_relaxed); }
  void           draw_text(const std::string& text, float x, float y);
  nlohmann::json call_native(std::uint64_t hash, const nlohmann::json& args);

private:
  std::atomic<std::uint64_t> frame_ { 0 };
  std::string host_module_name_;
  std::uint64_t host_module_base_ { 0 };
  std::uint64_t host_module_size_ { 0 };
};

}  // namespace trinim::hook
