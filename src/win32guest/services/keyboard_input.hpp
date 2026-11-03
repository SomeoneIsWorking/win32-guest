#pragma once

#include "win32guest/user/host_keys.hpp"

#include <cstdint>

namespace win32guest::process {
class Process;
} // namespace win32guest::process

namespace win32guest::services {

// A host key change on its way to the guest: to the thread of the first low-level keyboard hook
// while one is installed, else straight to the key state and the key message.
void route_key(process::Process &process, const user::KeyChange &change);

// The key changes waiting for `thread`'s hooks, each passed to the hook chain; a key no hook eats
// moves the key state and is posted as its key message.
void run_keyboard_hooks(process::Process &process, std::uint32_t thread);

} // namespace win32guest::services
