#pragma once

#include <cstdint>

namespace win32guest::net {

// The process's Winsock state: WSAStartup and WSACleanup nest, and sockets exist only while a
// start-up is outstanding.
class Winsock {
public:
  void start() {
    ++starts_;
  }
  // False when no start-up is outstanding.
  bool stop() {
    if (starts_ == 0) {
      return false;
    }
    --starts_;
    return true;
  }
  [[nodiscard]] bool started() const {
    return starts_ != 0;
  }

private:
  std::uint32_t starts_ = 0;
};

} // namespace win32guest::net
