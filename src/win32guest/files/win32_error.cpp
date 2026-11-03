#include "win32guest/files/win32_error.hpp"

#include <cerrno>

namespace win32guest::files {
namespace {

constexpr std::uint32_t kErrorTooManyOpenFiles = 4;
constexpr std::uint32_t kErrorGenFailure = 31;
constexpr std::uint32_t kErrorFileExists = 80;
constexpr std::uint32_t kErrorInvalidParameter = 87;
constexpr std::uint32_t kErrorDiskFull = 112;
constexpr std::uint32_t kErrorDirNotEmpty = 145;
constexpr std::uint32_t kErrorFilenameExcedRange = 206;

} // namespace

std::uint32_t win32_error(int host_errno) {
  switch (host_errno) {
  case ENOENT:
    return kErrorFileNotFound;
  case ENOTDIR:
    return kErrorPathNotFound;
  case EACCES:
  case EPERM:
  case EISDIR:
  case EROFS:
    return kErrorAccessDenied;
  case EEXIST:
    return kErrorFileExists;
  case ENOSPC:
    return kErrorDiskFull;
  case EMFILE:
  case ENFILE:
    return kErrorTooManyOpenFiles;
  case ENAMETOOLONG:
    return kErrorFilenameExcedRange;
  case ENOTEMPTY:
    return kErrorDirNotEmpty;
  case EINVAL:
    return kErrorInvalidParameter;
  default:
    return kErrorGenFailure;
  }
}

} // namespace win32guest::files
