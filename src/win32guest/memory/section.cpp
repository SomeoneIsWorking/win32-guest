#include "win32guest/memory/section.hpp"

#include <sys/mman.h>
#include <unistd.h>

#include <cerrno>
#include <system_error>

namespace win32guest::memory {

Section::Section(std::uint64_t size) : descriptor_(memfd_create("win32guest-section", MFD_CLOEXEC)), size_(size) {
  if (descriptor_ < 0) {
    throw std::system_error(errno, std::generic_category(), "create a file mapping");
  }
  if (ftruncate(descriptor_, static_cast<off_t>(size)) != 0) {
    const int error = errno;
    close(descriptor_);
    throw std::system_error(error, std::generic_category(), "size a file mapping");
  }
}

Section::~Section() {
  close(descriptor_);
}

} // namespace win32guest::memory
