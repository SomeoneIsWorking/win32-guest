#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace win32guest::net {

// One HTTP request as a guest client asked for it.
struct HttpExchange {
  std::string method;
  std::string url;
  std::string user_agent;
  std::vector<std::string> headers; // "Name: value"
  std::string body;
  // Zero waits without limit.
  std::chrono::milliseconds connect_timeout{0};
  std::chrono::milliseconds receive_timeout{0};
};

struct HttpResponse {
  std::uint32_t status = 0;
  std::string status_text;
  std::string version; // "HTTP/1.1"
  std::vector<std::pair<std::string, std::string>> headers;
  std::string body;
};

// Why an exchange produced no response, in the terms WinHTTP reports.
enum class HttpFailure : std::uint8_t { NameNotResolved, CannotConnect, Timeout, SecureFailure, ConnectionError };

struct HttpOutcome {
  std::optional<HttpResponse> response; // empty on failure
  HttpFailure failure = HttpFailure::ConnectionError;
  std::string detail;
};

// Performs `exchange` over the host network, blocking until the whole response has arrived.
// Redirects are followed as WinHTTP's default policy does: never from HTTPS to HTTP. Bodies are
// returned as sent, without content decoding; certificates are checked against the host's store.
[[nodiscard]] HttpOutcome perform(const HttpExchange &exchange);

} // namespace win32guest::net
