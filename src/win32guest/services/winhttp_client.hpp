#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// WINHTTP synchronous sessions over the host network.
std::span<const imports::Service> winhttp_client();

} // namespace win32guest::services
