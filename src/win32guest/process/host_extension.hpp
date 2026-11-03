#pragma once

namespace win32guest::process {

// State a port's own host services keep for one process, such as a host-owned module's guest
// objects. The port hands it over in ProcessOptions; its services reach it with Process::extension.
class HostExtension {
public:
  HostExtension() = default;
  HostExtension(const HostExtension &) = delete;
  HostExtension &operator=(const HostExtension &) = delete;
  HostExtension(HostExtension &&) = delete;
  HostExtension &operator=(HostExtension &&) = delete;
  virtual ~HostExtension() = default;
};

} // namespace win32guest::process
