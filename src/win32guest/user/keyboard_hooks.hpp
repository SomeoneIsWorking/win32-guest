#pragma once

#include "win32guest/user/user_handles.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace win32guest::user {

// A hook's guest procedure and the thread that installed it, whose message retrieval runs it.
struct HookProcedure {
  std::uint32_t thread;
  std::uint32_t procedure;
};

// One WH_KEYBOARD_LL hook.
class KeyboardHook final : public UserObject {
public:
  explicit KeyboardHook(HookProcedure procedure) : procedure_(procedure) {}
  [[nodiscard]] std::uint32_t thread() const {
    return procedure_.thread;
  }
  [[nodiscard]] std::uint32_t procedure() const {
    return procedure_.procedure;
  }

private:
  HookProcedure procedure_;
};

// The low-level keyboard hook chain by HHOOK, the newest first.
class KeyboardHooks {
public:
  void add(std::uint32_t hook) {
    chain_.insert(chain_.begin(), hook);
  }
  bool remove(std::uint32_t hook);
  [[nodiscard]] std::optional<std::uint32_t> first() const;
  // The hook after `hook` in the chain; empty at its end or for a hook not in it.
  [[nodiscard]] std::optional<std::uint32_t> after(std::uint32_t hook) const;

private:
  std::vector<std::uint32_t> chain_;
};

} // namespace win32guest::user
