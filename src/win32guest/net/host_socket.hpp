#pragma once

#include "win32guest/kernel/kernel_object.hpp"

#include <cstdint>

namespace win32guest::net {

// One Winsock SOCKET over a host socket. Blocking unless ioctlsocket(FIONBIO) said otherwise, as
// Windows creates it; the host descriptor itself is always non-blocking so a blocking call can wait
// with the guest lock released.
class HostSocket final : public kernel::KernelObject {
public:
  explicit HostSocket(int descriptor) : descriptor_(descriptor) {}
  ~HostSocket() override;
  HostSocket(const HostSocket &) = delete;
  HostSocket &operator=(const HostSocket &) = delete;
  HostSocket(HostSocket &&) = delete;
  HostSocket &operator=(HostSocket &&) = delete;

  [[nodiscard]] int descriptor() const {
    return descriptor_;
  }
  [[nodiscard]] bool blocking() const {
    return blocking_;
  }
  void set_blocking(bool blocking) {
    blocking_ = blocking;
  }
  // SO_RCVTIMEO and SO_SNDTIMEO in milliseconds; 0 waits forever, as on Windows.
  [[nodiscard]] std::uint32_t receive_timeout() const {
    return receive_timeout_;
  }
  [[nodiscard]] std::uint32_t send_timeout() const {
    return send_timeout_;
  }
  void set_receive_timeout(std::uint32_t milliseconds) {
    receive_timeout_ = milliseconds;
  }
  void set_send_timeout(std::uint32_t milliseconds) {
    send_timeout_ = milliseconds;
  }

private:
  int descriptor_;
  bool blocking_ = true;
  std::uint32_t receive_timeout_ = 0;
  std::uint32_t send_timeout_ = 0;
};

} // namespace win32guest::net
