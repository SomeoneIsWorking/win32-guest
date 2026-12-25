#include "win32guest/net/http_transfer.hpp"

#include <curl/curl.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>

namespace win32guest::net {
namespace {

constexpr long kMaxRedirects = 10;
constexpr long kLowSpeedBytes = 1;
constexpr std::string_view kStatusLinePrefix = "HTTP/";

struct EasyDeleter {
  void operator()(CURL *easy) const {
    curl_easy_cleanup(easy);
  }
};
struct ListDeleter {
  void operator()(curl_slist *list) const {
    curl_slist_free_all(list);
  }
};

std::string_view trimmed(std::string_view text) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
    text.remove_prefix(1);
  }
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r' || text.back() == '\n')) {
    text.remove_suffix(1);
  }
  return text;
}

// Header lines of the last response only: a redirect or a 100 Continue starts the list again.
std::size_t on_header(char *data, std::size_t size, std::size_t count, void *user) {
  auto &response = *static_cast<HttpResponse *>(user);
  const std::string_view line = trimmed(std::string_view(data, size * count));
  if (line.starts_with(kStatusLinePrefix)) {
    response.headers.clear();
    const std::size_t first = line.find(' ');
    const std::size_t second = first == std::string_view::npos ? first : line.find(' ', first + 1);
    response.version = std::string(line.substr(0, first));
    response.status_text = second == std::string_view::npos ? std::string() : std::string(line.substr(second + 1));
  } else if (const std::size_t colon = line.find(':'); colon != std::string_view::npos) {
    response.headers.emplace_back(std::string(trimmed(line.substr(0, colon))),
                                  std::string(trimmed(line.substr(colon + 1))));
  }
  return size * count;
}

std::size_t on_body(char *data, std::size_t size, std::size_t count, void *user) {
  static_cast<HttpResponse *>(user)->body.append(data, size * count);
  return size * count;
}

#if defined(__ANDROID__)
// The certificates the device trusts, one after the other: Android keeps each in a file of its own, under names OpenSSL
// does not look for, and libcurl knows of no place there.
std::string trusted_certificates() {
  std::string all;
  // The first since Android 14.
  for (const char *const folder : {"/apex/com.android.conscrypt/cacerts", "/system/etc/security/cacerts"}) {
    std::error_code error;
    for (const auto &entry : std::filesystem::directory_iterator(folder, error)) {
      std::ifstream file(entry.path(), std::ios::binary);
      all.append(std::istreambuf_iterator<char>(file), {});
      all += '\n';
    }
    if (!all.empty()) {
      break;
    }
  }
  return all;
}

void trust_the_devices_certificates(CURL *handle) {
  static std::string certificates = trusted_certificates();
  curl_blob blob{.data = certificates.data(), .len = certificates.size(), .flags = CURL_BLOB_NOCOPY};
  curl_easy_setopt(handle, CURLOPT_CAINFO_BLOB, &blob);
}
#endif

HttpFailure failure_of(CURLcode code) {
  switch (code) {
  case CURLE_COULDNT_RESOLVE_HOST:
  case CURLE_COULDNT_RESOLVE_PROXY:
    return HttpFailure::NameNotResolved;
  case CURLE_COULDNT_CONNECT:
    return HttpFailure::CannotConnect;
  case CURLE_OPERATION_TIMEDOUT:
    return HttpFailure::Timeout;
  case CURLE_PEER_FAILED_VERIFICATION:
  case CURLE_SSL_CONNECT_ERROR:
  case CURLE_SSL_CERTPROBLEM:
  case CURLE_SSL_CACERT_BADFILE:
    return HttpFailure::SecureFailure;
  default:
    return HttpFailure::ConnectionError;
  }
}

} // namespace

HttpOutcome perform(const HttpExchange &exchange) {
  const std::unique_ptr<CURL, EasyDeleter> easy(curl_easy_init());
  if (!easy) {
    return {std::nullopt, HttpFailure::ConnectionError, "curl_easy_init failed"};
  }
  curl_slist *list = nullptr;
  for (const std::string &header : exchange.headers) {
    curl_slist *grown = curl_slist_append(list, header.c_str());
    if (grown == nullptr) {
      curl_slist_free_all(list);
      return {std::nullopt, HttpFailure::ConnectionError, "curl_slist_append failed"};
    }
    list = grown;
  }
  const std::unique_ptr<curl_slist, ListDeleter> headers(list);
  HttpResponse response;
  CURL *handle = easy.get();
  const bool secure = exchange.url.starts_with("https:");
  curl_easy_setopt(handle, CURLOPT_URL, exchange.url.c_str());
  curl_easy_setopt(handle, CURLOPT_CUSTOMREQUEST, exchange.method.c_str());
  curl_easy_setopt(handle, CURLOPT_NOBODY, exchange.method == "HEAD" ? 1L : 0L);
  curl_easy_setopt(handle, CURLOPT_USERAGENT, exchange.user_agent.c_str());
  curl_easy_setopt(handle, CURLOPT_HTTPHEADER, headers.get());
  if (!exchange.body.empty() || exchange.method == "POST" || exchange.method == "PUT") {
    curl_easy_setopt(handle, CURLOPT_POSTFIELDS, exchange.body.data());
    curl_easy_setopt(handle, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(exchange.body.size()));
  }
  curl_easy_setopt(handle, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(handle, CURLOPT_MAXREDIRS, kMaxRedirects);
  curl_easy_setopt(handle, CURLOPT_REDIR_PROTOCOLS_STR, secure ? "https" : "http,https");
  curl_easy_setopt(handle, CURLOPT_PROTOCOLS_STR, "http,https");
  curl_easy_setopt(handle, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(handle, CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(exchange.connect_timeout.count()));
  if (exchange.receive_timeout.count() > 0) {
    // WinHTTP's receive timeout bounds each wait for data, not the whole transfer.
    curl_easy_setopt(handle, CURLOPT_LOW_SPEED_LIMIT, kLowSpeedBytes);
    curl_easy_setopt(handle,
                     CURLOPT_LOW_SPEED_TIME,
                     static_cast<long>(std::chrono::ceil<std::chrono::seconds>(exchange.receive_timeout).count()));
  }
  curl_easy_setopt(handle, CURLOPT_HEADERFUNCTION, on_header);
  curl_easy_setopt(handle, CURLOPT_HEADERDATA, &response);
  curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, on_body);
  curl_easy_setopt(handle, CURLOPT_WRITEDATA, &response);
#if defined(__ANDROID__)
  trust_the_devices_certificates(handle);
#endif
  const CURLcode code = curl_easy_perform(handle);
  if (code != CURLE_OK) {
    return {std::nullopt, failure_of(code), curl_easy_strerror(code)};
  }
  long status = 0;
  curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &status);
  response.status = static_cast<std::uint32_t>(status);
  return {std::move(response), HttpFailure::ConnectionError, {}};
}

} // namespace win32guest::net
