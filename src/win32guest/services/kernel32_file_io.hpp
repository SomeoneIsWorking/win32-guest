#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 file handles on the mounted host files: CreateFile, reads and writes, the file pointer
// and size, attributes, times and deletion.
std::span<const imports::Service> kernel32_file_io();

} // namespace win32guest::services
