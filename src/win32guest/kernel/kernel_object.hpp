#pragma once

namespace win32guest::kernel {

// Anything a guest handle can name.
class KernelObject {
public:
  KernelObject() = default;
  KernelObject(const KernelObject &) = delete;
  KernelObject &operator=(const KernelObject &) = delete;
  KernelObject(KernelObject &&) = delete;
  KernelObject &operator=(KernelObject &&) = delete;
  virtual ~KernelObject() = default;
};

} // namespace win32guest::kernel
