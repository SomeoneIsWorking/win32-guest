#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 events, mutexes and semaphores, and the waits on any waitable handle.
std::span<const imports::Service> kernel32_sync_objects();

} // namespace win32guest::services
