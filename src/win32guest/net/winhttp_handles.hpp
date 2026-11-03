#pragma once

#include "win32guest/kernel/kernel_object.hpp"
#include "win32guest/net/http_transfer.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace win32guest::net {

// WinHttpSetTimeouts' four limits; WinHTTP's defaults until a caller sets them.
struct HttpTimeouts {
  std::chrono::milliseconds resolve{0};
  std::chrono::milliseconds connect{60'000};
  std::chrono::milliseconds send{30'000};
  std::chrono::milliseconds receive{30'000};
};

// A WinHttpOpen session: the user agent, the timeouts its requests start with, the status callback.
class HttpSession final : public kernel::KernelObject {
public:
  explicit HttpSession(std::string user_agent) : user_agent(std::move(user_agent)) {}

  std::string user_agent;
  HttpTimeouts timeouts;
  std::uint32_t callback = 0; // guest WINHTTP_STATUS_CALLBACK, 0 for none
  std::uint32_t callback_flags = 0;
};

// A WinHttpConnect handle: one server of a session. Port 0 is the scheme's default.
class HttpConnection final : public kernel::KernelObject {
public:
  HttpConnection(std::shared_ptr<HttpSession> session, std::string host, std::uint16_t port)
      : session(std::move(session)), host(std::move(host)), port(port) {}

  std::shared_ptr<HttpSession> session;
  std::string host;
  std::uint16_t port;
};

// A WinHttpOpenRequest handle through its life: opened, sent (its body possibly still arriving
// through WinHttpWriteData), answered, then read.
class HttpRequest final : public kernel::KernelObject {
public:
  HttpRequest(std::shared_ptr<HttpConnection> connection, HttpExchange exchange, HttpTimeouts timeouts)
      : connection(std::move(connection)), exchange(std::move(exchange)), timeouts(timeouts) {}

  std::shared_ptr<HttpConnection> connection;
  HttpExchange exchange;
  HttpTimeouts timeouts;
  std::uint32_t context = 0;
  bool sent = false;
  std::size_t body_length = 0; // the total the sender announced
  std::optional<HttpResponse> response;
  std::size_t read_offset = 0;
};

} // namespace win32guest::net
