#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 structured exception services: RaiseException and RtlUnwind.
std::span<const imports::Service> kernel32_exceptions();

} // namespace win32guest::services
