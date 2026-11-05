#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// The processor topology: one group, one NUMA node and one package of single-thread cores.
std::span<const imports::Service> kernel32_processors();

} // namespace win32guest::services
