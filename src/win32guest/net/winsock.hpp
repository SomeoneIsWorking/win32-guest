#pragma once

#include <cstdint>
#include <unordered_map>

namespace win32guest::net {

// The results Winsock returns in storage it owns, each valid until the same thread's next call of
// that kind.
enum class ThreadBuffer : std::uint8_t {
  AddressText, // inet_ntoa
  HostEntry,   // gethostbyname, gethostbyaddr
};

// The process's Winsock state: WSAStartup and WSACleanup nest, and sockets exist only while a
// start-up is outstanding; the blocks each thread's inet_ntoa and host lookups return.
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
  // The guest block Winsock keeps per thread for one kind of result; 0 before the thread's first.
  [[nodiscard]] std::uint32_t thread_buffer(std::uint32_t thread, ThreadBuffer kind) const {
    const auto found = buffers_.find(key(thread, kind));
    return found == buffers_.end() ? 0 : found->second;
  }
  void set_thread_buffer(std::uint32_t thread, ThreadBuffer kind, std::uint32_t buffer) {
    buffers_.insert_or_assign(key(thread, kind), buffer);
  }

private:
  std::uint32_t starts_ = 0;
  static std::uint64_t key(std::uint32_t thread, ThreadBuffer kind) {
    return (static_cast<std::uint64_t>(thread) << 8U) | static_cast<std::uint8_t>(kind);
  }

  std::unordered_map<std::uint64_t, std::uint32_t> buffers_;
};

} // namespace win32guest::net
