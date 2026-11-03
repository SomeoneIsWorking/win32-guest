#include "win32guest/files/win32_error.hpp"

#include "win32guest/abi/win32_errors.hpp"

#include <cerrno>

namespace win32guest::files {
namespace {} // namespace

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
