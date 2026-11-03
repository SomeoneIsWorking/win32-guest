#pragma once

#include <cstdint>

namespace win32guest::files {

// The Win32 error a file service reports for a host errno; ENOENT is ERROR_FILE_NOT_FOUND, and a
// caller whose parent directory is missing reports ERROR_PATH_NOT_FOUND instead.
[[nodiscard]] std::uint32_t win32_error(int host_errno);

} // namespace win32guest::files
