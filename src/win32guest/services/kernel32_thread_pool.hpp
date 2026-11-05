#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// Registered waits, thread pool timers and thread pool waits, each on its own pool worker thread.
std::span<const imports::Service> kernel32_thread_pool();

} // namespace win32guest::services
