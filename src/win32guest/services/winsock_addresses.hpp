#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// Winsock's conversions between socket addresses and their text.
std::span<const imports::Service> winsock_addresses();

} // namespace win32guest::services
