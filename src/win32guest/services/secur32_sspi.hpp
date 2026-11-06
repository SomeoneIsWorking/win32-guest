#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// SSPI's entry point and its function table; a method without an answer stops by name.
std::span<const imports::Service> secur32_sspi();

} // namespace win32guest::services
