#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 code pages, string conversion, character types, case mapping and the user locale.
std::span<const imports::Service> kernel32_text();

} // namespace win32guest::services
