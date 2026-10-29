#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 heaps: Heap*, and Local*/Global* over the process heap.
std::span<const imports::Service> kernel32_heap();

} // namespace win32guest::services
