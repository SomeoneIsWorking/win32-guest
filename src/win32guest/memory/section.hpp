#pragma once

#include "win32guest/kernel/kernel_object.hpp"

#include <cstdint>

namespace win32guest::memory {

// A pagefile-backed file mapping: zero-filled host shared memory that every view maps, so writes
// through one view show in the others.
class Section final : public kernel::KernelObject {
public:
  // Throws std::system_error when the host cannot make the memory.
  explicit Section(std::uint64_t size);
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

private:
  int descriptor_;
  std::uint64_t size_;
};

} // namespace win32guest::memory
