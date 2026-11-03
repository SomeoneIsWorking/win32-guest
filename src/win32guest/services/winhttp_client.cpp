#include "win32guest/services/winhttp_client.hpp"

#include "win32guest/net/http_transfer.hpp"
#include "win32guest/net/winhttp_handles.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>
#include <lucent/text.h>

#include <algorithm>
#include <array>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kErrorInvalidHandle = 6;
constexpr std::uint32_t kErrorInsufficientBuffer = 122;
constexpr std::uint32_t kErrorWinHttpTimeout = 12002;
constexpr std::uint32_t kErrorWinHttpInvalidUrl = 12005;
constexpr std::uint32_t kErrorWinHttpUnrecognizedScheme = 12006;
constexpr std::uint32_t kErrorWinHttpNameNotResolved = 12007;
constexpr std::uint32_t kErrorWinHttpIncorrectHandleState = 12019;
constexpr std::uint32_t kErrorWinHttpCannotConnect = 12029;
constexpr std::uint32_t kErrorWinHttpConnectionError = 12030;
constexpr std::uint32_t kErrorWinHttpHeaderNotFound = 12150;
constexpr std::uint32_t kErrorWinHttpSecureFailure = 12175;
constexpr std::uint32_t kInvalidStatusCallback = 0xffffffff;
// WinHttpOpen flags and access types.
constexpr std::uint32_t kFlagAsync = 0x10000000;
constexpr std::uint32_t kAccessNamedProxy = 3;
// WinHttpOpenRequest's WINHTTP_FLAG_SECURE.
constexpr std::uint32_t kFlagSecure = 0x00800000;
// The secure-failure notification, and the detail flag it carries.
constexpr std::uint32_t kCallbackSecureFailure = 0x00010000;
constexpr std::uint32_t kSecureFailureChannelError = 0x80000000;
// URL_COMPONENTS and INTERNET_SCHEME.
constexpr std::uint32_t kSchemeHttp = 1;
constexpr std::uint32_t kSchemeHttps = 2;
constexpr std::uint16_t kPortHttp = 80;
constexpr std::uint16_t kPortHttps = 443;
// WinHttpQueryHeaders info levels and modifiers.
constexpr std::uint32_t kQueryLevelMask = 0x0000ffff;
constexpr std::uint32_t kQueryFlagNumber = 0x20000000;
constexpr std::uint32_t kQueryFlagRequestHeaders = 0x80000000;
constexpr std::uint32_t kQueryContentType = 1;
constexpr std::uint32_t kQueryContentLength = 5;
constexpr std::uint32_t kQueryDate = 9;
constexpr std::uint32_t kQueryLastModified = 11;
constexpr std::uint32_t kQueryVersion = 18;
constexpr std::uint32_t kQueryStatusCode = 19;
constexpr std::uint32_t kQueryStatusText = 20;
constexpr std::uint32_t kQueryRawHeaders = 21;
constexpr std::uint32_t kQueryRawHeadersCrlf = 22;
constexpr std::uint32_t kQueryLocation = 33;
constexpr std::uint32_t kQueryCustom = 65535;
constexpr std::uint32_t kNullTerminated = 0xffffffff;

// A UTF-16 argument of `length` units, or NUL-terminated when `length` is -1 (or 0 where allowed).
struct GuestText {
  std::uint32_t address;
  std::uint32_t length;
};
std::u16string wide_at(const abi::GuestCall &call, GuestText text_arg) {
  const std::uint32_t address = text_arg.address;
  const std::uint32_t length = text_arg.length;
  if (length == kNullTerminated || length == 0) {
    if (auto text = call.memory().read_wide_string(address)) {
      return *text;
    }
    throw std::runtime_error(std::format("WinHTTP string at {:#010x} is unmapped", address));
  }
  std::vector<std::uint8_t> bytes(std::size_t{length} * 2);
  if (!call.memory().read(address, bytes)) {
    throw std::runtime_error(std::format("WinHTTP string at {:#010x} is unmapped", address));
  }
  std::u16string text(length, u'\0');
  for (std::size_t i = 0; i < text.size(); ++i) {
    text[i] = static_cast<char16_t>(bytes[i * 2] | (bytes[(i * 2) + 1] << 8));
  }
  return text;
}

template <class T> std::shared_ptr<T> handle_arg(abi::GuestCall &call, process::Process &process, unsigned index) {
  auto object = process.handles().get<T>(call.arg(index));
  if (object == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
  }
  return object;
}

std::uint32_t error_of(net::HttpFailure failure) {
  switch (failure) {
  case net::HttpFailure::NameNotResolved:
    return kErrorWinHttpNameNotResolved;
  case net::HttpFailure::CannotConnect:
    return kErrorWinHttpCannotConnect;
  case net::HttpFailure::Timeout:
    return kErrorWinHttpTimeout;
  case net::HttpFailure::SecureFailure:
    return kErrorWinHttpSecureFailure;
  case net::HttpFailure::ConnectionError:
    return kErrorWinHttpConnectionError;
  }
  return kErrorWinHttpConnectionError;
}

// (agent, access type, proxy, bypass, flags)
void open(abi::GuestCall &call, process::Process &process) {
  if ((call.arg(4) & kFlagAsync) != 0) {
    throw std::runtime_error("asynchronous WinHTTP sessions are not implemented");
  }
  if (call.arg(1) == kAccessNamedProxy) {
    throw std::runtime_error("WinHTTP named proxies are not implemented");
  }
  const std::string agent = call.arg(0) == 0 ? std::string() : utf8_from_wide(call.wide_string_arg(0));
  call.ret(process.handles().insert(std::make_shared<net::HttpSession>(agent)));
}

// (session, callback, notification flags, reserved): the previous callback.
void set_status_callback(abi::GuestCall &call, process::Process &process) {
  const auto session = handle_arg<net::HttpSession>(call, process, 0);
  if (session == nullptr) {
    call.ret(kInvalidStatusCallback);
    return;
  }
  const std::uint32_t previous = std::exchange(session->callback, call.arg(1));
  session->callback_flags = call.arg(2);
  call.ret(previous);
}

// (session, server, port, reserved)
void connect(abi::GuestCall &call, process::Process &process) {
  auto session = handle_arg<net::HttpSession>(call, process, 0);
  if (session == nullptr) {
    call.ret(0);
    return;
  }
  const std::string host = utf8_from_wide(call.wide_string_arg(1));
  call.ret(process.handles().insert(
      std::make_shared<net::HttpConnection>(std::move(session), host, static_cast<std::uint16_t>(call.arg(2)))));
}

// (connection, verb, object name, version, referrer, accept types, flags)
void open_request(abi::GuestCall &call, process::Process &process) {
  auto connection = handle_arg<net::HttpConnection>(call, process, 0);
  if (connection == nullptr) {
    call.ret(0);
    return;
  }
  const bool secure = (call.arg(6) & kFlagSecure) != 0;
  const std::uint16_t port = connection->port != 0 ? connection->port : (secure ? kPortHttps : kPortHttp);
  const std::uint16_t default_port = secure ? kPortHttps : kPortHttp;
  std::string path = call.arg(2) == 0 ? std::string("/") : utf8_from_wide(call.wide_string_arg(2));
  if (!path.starts_with('/')) {
    path.insert(0, "/");
  }
  net::HttpExchange exchange;
  exchange.method = call.arg(1) == 0 ? std::string("GET") : utf8_from_wide(call.wide_string_arg(1));
  exchange.url = std::format("{}://{}{}{}",
                             secure ? "https" : "http",
                             connection->host,
                             port == default_port ? std::string() : std::format(":{}", port),
                             path);
  exchange.user_agent = connection->session->user_agent;
  if (call.arg(4) != 0) {
    exchange.headers.push_back("Referer: " + utf8_from_wide(call.wide_string_arg(4)));
  }
  std::string accept;
  for (std::uint32_t entry = call.arg(5); entry != 0; entry += 4) {
    const auto type = call.memory().read32(entry);
    if (!type) {
      throw std::runtime_error("WinHttpOpenRequest accept types are unmapped");
    }
    if (*type == 0) {
      break;
    }
    accept += (accept.empty() ? "" : ", ") + utf8_from_wide(wide_at(call, {*type, kNullTerminated}));
  }
  if (!accept.empty()) {
    exchange.headers.push_back("Accept: " + accept);
  }
  const net::HttpTimeouts timeouts = connection->session->timeouts;
  lucent::debug("http", "WinHttpOpenRequest {} {}", exchange.method, exchange.url);
  call.ret(process.handles().insert(std::make_shared<net::HttpRequest>(std::move(connection), exchange, timeouts)));
}

// (handle, resolve, connect, send, receive) on a session or a request.
void set_timeouts(abi::GuestCall &call, process::Process &process) {
  const net::HttpTimeouts timeouts{std::chrono::milliseconds(static_cast<std::int32_t>(call.arg(1))),
                                   std::chrono::milliseconds(static_cast<std::int32_t>(call.arg(2))),
                                   std::chrono::milliseconds(static_cast<std::int32_t>(call.arg(3))),
                                   std::chrono::milliseconds(static_cast<std::int32_t>(call.arg(4)))};
  if (auto session = process.handles().get<net::HttpSession>(call.arg(0))) {
    session->timeouts = timeouts;
  } else if (auto request = process.handles().get<net::HttpRequest>(call.arg(0))) {
    request->timeouts = timeouts;
  } else {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  call.ret(1);
}

std::chrono::milliseconds limit(std::chrono::milliseconds value) {
  return value.count() < 0 ? std::chrono::milliseconds(0) : value;
}

// Calls the session's secure-failure callback, as synchronous WinHTTP does on the failing thread.
void notify_secure_failure(abi::GuestCall &call, process::Process &process, const net::HttpRequest &request) {
  const net::HttpSession &session = *request.connection->session;
  if (session.callback == 0 || (session.callback_flags & kCallbackSecureFailure) == 0) {
    return;
  }
  const std::uint32_t handle = call.arg(0);
  X86pCpu &cpu = call.cpu();
  // The status word lives below the service's arguments for the callback's duration.
  cpu.reg[kX86pEsp] -= 16;
  const std::uint32_t status = cpu.reg[kX86pEsp];
  store32(call.memory(), status, kSecureFailureChannelError);
  const std::array<std::uint32_t, 5> args{handle, request.context, kCallbackSecureFailure, status, 4};
  static_cast<void>(process.threads().running(call.thread_id()).call(session.callback, args));
  cpu.reg[kX86pEsp] += 16;
}

// Runs the exchange with the guest lock released; false with the last error set on failure.
bool exchange(abi::GuestCall &call, process::Process &process, net::HttpRequest &request) {
  request.exchange.connect_timeout = limit(request.timeouts.resolve) + limit(request.timeouts.connect);
  request.exchange.receive_timeout = limit(request.timeouts.receive);
  net::HttpOutcome outcome;
  {
    const process::GuestLock::Released released(process.guest_lock());
    outcome = net::perform(request.exchange);
  }
  if (!outcome.response) {
    lucent::warn("http", "{} {} failed: {}", request.exchange.method, request.exchange.url, outcome.detail);
    if (outcome.failure == net::HttpFailure::SecureFailure) {
      notify_secure_failure(call, process, request);
    }
    call.set_last_error(error_of(outcome.failure));
    return false;
  }
  lucent::info("http",
               "{} {} -> {} ({} bytes)",
               request.exchange.method,
               request.exchange.url,
               outcome.response->status,
               outcome.response->body.size());
  request.response = std::move(outcome.response);
  return true;
}

// (request, headers, headers length, optional data, its length, total length, context)
void send_request(abi::GuestCall &call, process::Process &process) {
  const auto request = handle_arg<net::HttpRequest>(call, process, 0);
  if (request == nullptr) {
    call.ret(0);
    return;
  }
  if (call.arg(1) != 0) {
    const std::string block = utf8_from_wide(wide_at(call, {call.arg(1), call.arg(2)}));
    std::size_t start = 0;
    while (start < block.size()) {
      const std::size_t end = std::min(block.find("\r\n", start), block.size());
      if (end > start) {
        request->exchange.headers.push_back(block.substr(start, end - start));
      }
      start = end + 2;
    }
  }
  std::vector<std::uint8_t> data(call.arg(4));
  if (!data.empty() && !call.memory().read(call.arg(3), data)) {
    throw std::runtime_error("WinHttpSendRequest optional data is unmapped");
  }
  request->exchange.body.assign(data.begin(), data.end());
  request->body_length = std::max<std::size_t>(call.arg(5), data.size());
  request->context = call.arg(6);
  request->sent = true;
  request->response.reset();
  request->read_offset = 0;
  if (request->exchange.body.size() < request->body_length) {
    call.ret(1);
    return;
  }
  call.ret(exchange(call, process, *request) ? 1 : 0);
}

// (request, buffer, bytes, written)
void write_data(abi::GuestCall &call, process::Process &process) {
  const auto request = handle_arg<net::HttpRequest>(call, process, 0);
  if (request == nullptr) {
    call.ret(0);
    return;
  }
  if (!request->sent || request->response || request->exchange.body.size() >= request->body_length) {
    call.set_last_error(kErrorWinHttpIncorrectHandleState);
    call.ret(0);
    return;
  }
  std::vector<std::uint8_t> data(call.arg(2));
  if (!data.empty() && !call.memory().read(call.arg(1), data)) {
    throw std::runtime_error("WinHttpWriteData buffer is unmapped");
  }
  request->exchange.body.append(data.begin(), data.end());
  if (call.arg(3) != 0) {
    store32(call.memory(), call.arg(3), static_cast<std::uint32_t>(data.size()));
  }
  if (request->exchange.body.size() < request->body_length) {
    call.ret(1);
    return;
  }
  call.ret(exchange(call, process, *request) ? 1 : 0);
}

// (request, reserved): the exchange already finished when the last body byte was sent.
void receive_response(abi::GuestCall &call, process::Process &process) {
  const auto request = handle_arg<net::HttpRequest>(call, process, 0);
  if (request == nullptr) {
    call.ret(0);
    return;
  }
  if (!request->response) {
    call.set_last_error(kErrorWinHttpIncorrectHandleState);
    call.ret(0);
    return;
  }
  call.ret(1);
}

std::string standard_header_name(std::uint32_t level) {
  switch (level) {
  case kQueryContentType:
    return "Content-Type";
  case kQueryContentLength:
    return "Content-Length";
  case kQueryDate:
    return "Date";
  case kQueryLastModified:
    return "Last-Modified";
  case kQueryLocation:
    return "Location";
  default:
    throw std::runtime_error(std::format("WinHttpQueryHeaders level {} is not implemented", level));
  }
}

// The values of header `name` in order of arrival.
std::vector<std::string> header_values(const net::HttpResponse &response, std::string_view name) {
  std::vector<std::string> values;
  for (const auto &[key, value] : response.headers) {
    if (lucent::text::ascii_iequals(key, name)) {
      values.push_back(value);
    }
  }
  return values;
}

// (request, info level, name, buffer, buffer bytes, index)
void query_headers(abi::GuestCall &call, process::Process &process) {
  const auto request = handle_arg<net::HttpRequest>(call, process, 0);
  if (request == nullptr) {
    call.ret(0);
    return;
  }
  const std::uint32_t info = call.arg(1);
  if ((info & kQueryFlagRequestHeaders) != 0) {
    throw std::runtime_error("WinHttpQueryHeaders on request headers is not implemented");
  }
  if (!request->response) {
    call.set_last_error(kErrorWinHttpIncorrectHandleState);
    call.ret(0);
    return;
  }
  const net::HttpResponse &response = *request->response;
  const std::uint32_t level = info & kQueryLevelMask;
  const std::uint32_t index_address = call.arg(5);
  const std::uint32_t index = index_address == 0 ? 0 : load32(call.memory(), index_address);
  std::optional<std::string> value;
  bool indexed = false;
  switch (level) {
  case kQueryStatusCode:
    value = std::to_string(response.status);
    break;
  case kQueryStatusText:
    value = response.status_text;
    break;
  case kQueryVersion:
    value = response.version;
    break;
  case kQueryRawHeaders:
  case kQueryRawHeadersCrlf: {
    const std::string_view separator = level == kQueryRawHeaders ? std::string_view("\0", 1) : "\r\n";
    std::string raw = std::format("{} {} {}", response.version, response.status, response.status_text);
    raw += separator;
    for (const auto &[key, header] : response.headers) {
      raw += key;
      raw += ": ";
      raw += header;
      raw += separator;
    }
    raw += separator;
    value = std::move(raw);
    break;
  }
  default: {
    const std::string name =
        level == kQueryCustom ? utf8_from_wide(call.wide_string_arg(2)) : standard_header_name(level);
    const std::vector<std::string> values = header_values(response, name);
    indexed = true;
    if (index < values.size()) {
      value = values[index];
    }
  }
  }
  if (!value) {
    call.set_last_error(kErrorWinHttpHeaderNotFound);
    call.ret(0);
    return;
  }
  const std::uint32_t length_address = call.arg(4);
  const std::uint32_t capacity = load32(call.memory(), length_address);
  if ((info & kQueryFlagNumber) != 0) {
    if (capacity < 4 || call.arg(3) == 0) {
      store32(call.memory(), length_address, 4);
      call.set_last_error(kErrorInsufficientBuffer);
      call.ret(0);
      return;
    }
    store32(call.memory(), call.arg(3), static_cast<std::uint32_t>(std::stoul(*value)));
    store32(call.memory(), length_address, 4);
  } else {
    const std::u16string text = wide(*value);
    const auto needed = static_cast<std::uint32_t>((text.size() + 1) * 2);
    if (call.arg(3) == 0 || capacity < needed) {
      store32(call.memory(), length_address, needed);
      call.set_last_error(kErrorInsufficientBuffer);
      call.ret(0);
      return;
    }
    copy_wide(call.memory(), {call.arg(3), capacity / 2}, text);
    store32(call.memory(), length_address, needed - 2);
  }
  if (indexed && index_address != 0) {
    store32(call.memory(), index_address, index + 1);
  }
  call.ret(1);
}

// (request, bytes available)
void query_data_available(abi::GuestCall &call, process::Process &process) {
  const auto request = handle_arg<net::HttpRequest>(call, process, 0);
  if (request == nullptr) {
    call.ret(0);
    return;
  }
  if (!request->response) {
    call.set_last_error(kErrorWinHttpIncorrectHandleState);
    call.ret(0);
    return;
  }
  if (call.arg(1) != 0) {
    store32(
        call.memory(), call.arg(1), static_cast<std::uint32_t>(request->response->body.size() - request->read_offset));
  }
  call.ret(1);
}

// (request, buffer, bytes to read, bytes read)
void read_data(abi::GuestCall &call, process::Process &process) {
  const auto request = handle_arg<net::HttpRequest>(call, process, 0);
  if (request == nullptr) {
    call.ret(0);
    return;
  }
  if (!request->response) {
    call.set_last_error(kErrorWinHttpIncorrectHandleState);
    call.ret(0);
    return;
  }
  const std::string &body = request->response->body;
  const std::size_t count = std::min<std::size_t>(call.arg(2), body.size() - request->read_offset);
  const auto *first = reinterpret_cast<const std::uint8_t *>(body.data()) + request->read_offset;
  if (count != 0 && !call.memory().write(call.arg(1), std::span(first, count))) {
    throw std::runtime_error("WinHttpReadData buffer is unmapped");
  }
  request->read_offset += count;
  if (call.arg(3) != 0) {
    store32(call.memory(), call.arg(3), static_cast<std::uint32_t>(count));
  }
  call.ret(1);
}

void close_handle(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t handle = call.arg(0);
  const bool winhttp = process.handles().get<net::HttpSession>(handle) != nullptr ||
                       process.handles().get<net::HttpConnection>(handle) != nullptr ||
                       process.handles().get<net::HttpRequest>(handle) != nullptr;
  if (!winhttp || !process.handles().close(handle)) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  call.ret(1);
}

// URL_COMPONENTS: each string component a (pointer, length) pair at these offsets.
struct UrlField {
  std::uint32_t offset;
  std::size_t begin;
  std::size_t length;
};

// Fills one string component: a pointer into the URL when the caller gave only a length, a copy
// when it gave a buffer, nothing when it gave neither. False when a buffer is too small.
bool store_url_field(
    abi::GuestCall &call, std::uint32_t components, std::uint32_t url, const std::u16string &text, UrlField field) {
  const std::uint32_t pointer = load32(call.memory(), components + field.offset);
  const std::uint32_t capacity = load32(call.memory(), components + field.offset + 4);
  if (capacity == 0) {
    return true;
  }
  const auto length = static_cast<std::uint32_t>(field.length);
  if (pointer == 0) {
    store32(call.memory(), components + field.offset, url + static_cast<std::uint32_t>(field.begin * 2));
    store32(call.memory(), components + field.offset + 4, length);
    return true;
  }
  if (capacity <= length) {
    store32(call.memory(), components + field.offset + 4, length + 1);
    return false;
  }
  copy_wide(call.memory(), {pointer, capacity}, std::u16string_view(text).substr(field.begin, field.length));
  store32(call.memory(), components + field.offset + 4, length);
  return true;
}

// (URL, length, flags, URL_COMPONENTS)
void crack_url(abi::GuestCall &call, process::Process & /*process*/) {
  if (call.arg(2) != 0) {
    throw std::runtime_error(std::format("WinHttpCrackUrl flags {:#x} are not implemented", call.arg(2)));
  }
  const std::uint32_t url = call.arg(0);
  const std::uint32_t components = call.arg(3);
  const std::u16string text = wide_at(call, {url, call.arg(1)});
  const std::size_t scheme_end = text.find(u"://");
  if (scheme_end == std::u16string::npos) {
    call.set_last_error(kErrorWinHttpInvalidUrl);
    call.ret(0);
    return;
  }
  const std::string scheme = lucent::text::ascii_lower(utf8_from_wide(text.substr(0, scheme_end)));
  if (scheme != "http" && scheme != "https") {
    call.set_last_error(kErrorWinHttpUnrecognizedScheme);
    call.ret(0);
    return;
  }
  const bool secure = scheme == "https";
  const std::size_t host_begin = scheme_end + 3;
  const std::size_t authority_end = std::min(text.find_first_of(u"/?#", host_begin), text.size());
  const std::size_t at = text.find(u'@', host_begin);
  const bool credentials = at != std::u16string::npos && at < authority_end;
  const std::size_t name_begin = credentials ? at + 1 : host_begin;
  const std::size_t colon = text.find(u':', name_begin);
  const bool has_port = colon != std::u16string::npos && colon < authority_end;
  const std::size_t host_end = has_port ? colon : authority_end;
  std::uint16_t port = secure ? kPortHttps : kPortHttp;
  if (has_port) {
    const std::string digits = utf8_from_wide(text.substr(colon + 1, authority_end - colon - 1));
    if (digits.empty() || digits.size() > 5 ||
        !std::ranges::all_of(digits,
                             [](char c) {
                               return c >= '0' && c <= '9';
                             }) ||
        std::stoul(digits) > 0xffff) {
      call.set_last_error(kErrorWinHttpInvalidUrl);
      call.ret(0);
      return;
    }
    port = static_cast<std::uint16_t>(std::stoul(digits));
  }
  const std::size_t extra_begin = std::min(text.find_first_of(u"?#", authority_end), text.size());
  const bool split_extra = load32(call.memory(), components + 56) != 0;
  const std::size_t user_end = credentials ? std::min(text.find(u':', host_begin), at) : host_begin;
  const std::array<UrlField, 6> fields{{
      {4, 0, scheme_end},
      {16, name_begin, host_end - name_begin},
      {28, host_begin, credentials ? user_end - host_begin : 0},
      {36,
       credentials && user_end < at ? user_end + 1 : host_begin,
       credentials && user_end < at ? at - user_end - 1 : 0},
      {44, authority_end, (split_extra ? extra_begin : text.size()) - authority_end},
      {52, extra_begin, split_extra ? text.size() - extra_begin : 0},
  }};
  bool fitted = true;
  for (const UrlField &field : fields) {
    fitted = store_url_field(call, components, url, text, field) && fitted;
  }
  store32(call.memory(), components + 12, secure ? kSchemeHttps : kSchemeHttp);
  std::array<std::uint8_t, 2> port_bytes{static_cast<std::uint8_t>(port), static_cast<std::uint8_t>(port >> 8)};
  if (!call.memory().write(components + 24, port_bytes)) {
    throw std::runtime_error("URL_COMPONENTS is unmapped");
  }
  if (!fitted) {
    call.set_last_error(kErrorInsufficientBuffer);
    call.ret(0);
    return;
  }
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"winhttp.dll", "WinHttpOpen"}, open, 5},
    imports::Service{{"winhttp.dll", "WinHttpSetStatusCallback"}, set_status_callback, 4},
    imports::Service{{"winhttp.dll", "WinHttpConnect"}, connect, 4},
    imports::Service{{"winhttp.dll", "WinHttpOpenRequest"}, open_request, 7},
    imports::Service{{"winhttp.dll", "WinHttpSetTimeouts"}, set_timeouts, 5},
    imports::Service{{"winhttp.dll", "WinHttpSendRequest"}, send_request, 7},
    imports::Service{{"winhttp.dll", "WinHttpWriteData"}, write_data, 4},
    imports::Service{{"winhttp.dll", "WinHttpReceiveResponse"}, receive_response, 2},
    imports::Service{{"winhttp.dll", "WinHttpQueryHeaders"}, query_headers, 6},
    imports::Service{{"winhttp.dll", "WinHttpQueryDataAvailable"}, query_data_available, 2},
    imports::Service{{"winhttp.dll", "WinHttpReadData"}, read_data, 4},
    imports::Service{{"winhttp.dll", "WinHttpCloseHandle"}, close_handle, 1},
    imports::Service{{"winhttp.dll", "WinHttpCrackUrl"}, crack_url, 4},
};

} // namespace

std::span<const imports::Service> winhttp_client() {
  return kServices;
}

} // namespace win32guest::services
