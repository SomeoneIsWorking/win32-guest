#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// IP Helper's adapter list over the host's interfaces.
std::span<const imports::Service> iphlpapi_adapters();

} // namespace win32guest::services
