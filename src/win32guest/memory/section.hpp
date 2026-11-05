#pragma once

#include "win32guest/kernel/kernel_object.hpp"

#include <cstdint>

namespace win32guest::memory {

// A file mapping: host memory every view maps. A pagefile-backed section is zero-filled shared memory,
// so writes through one view show in the others; a file-backed one maps the file, its views writing
// through to it only when the section shares writes.
class Section final : public kernel::KernelObject {
public:
  // An open host file the section maps, its descriptor owned by the section.
  struct File {
    int descriptor;
    std::uint64_t size;
    bool shared_writes;
  };

  // Throws std::system_error when the host cannot make the memory.
  explicit Section(std::uint64_t size);
  explicit Section(File file) : descriptor_(file.descriptor), size_(file.size), shared_writes_(file.shared_writes) {}
  ~Section() override;
  Section(const Section &) = delete;
  Section &operator=(const Section &) = delete;
  Section(Section &&) = delete;
  Section &operator=(Section &&) = delete;

  [[nodiscard]] int descriptor() const {
    return descriptor_;
  }
  [[nodiscard]] std::uint64_t size() const {
    return size_;
  }
  // Whether a writable view's writes reach the section's memory; otherwise each view is private.
  [[nodiscard]] bool shared_writes() const {
    return shared_writes_;
  }

private:
  int descriptor_;
  std::uint64_t size_;
  bool shared_writes_ = true;
};

} // namespace win32guest::memory
