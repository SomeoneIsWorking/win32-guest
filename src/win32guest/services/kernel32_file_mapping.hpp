#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// CreateFileMapping of pagefile-backed sections, MapViewOfFile and UnmapViewOfFile.
std::span<const imports::Service> kernel32_file_mapping();

} // namespace win32guest::services
