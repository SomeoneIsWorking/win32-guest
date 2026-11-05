#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// System certificate stores: ROOT holds the host's trust roots, the others are empty.
std::span<const imports::Service> crypt32_stores();

} // namespace win32guest::services
