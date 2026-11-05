#include "win32guest/security/trust_roots.hpp"

#include <lucent/log.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

namespace win32guest::security {
namespace {

constexpr std::array<std::string_view, 3> kBundles{
    "/etc/ssl/certs/ca-certificates.crt", // Debian, Fedora, Arch
    "/etc/ssl/cert.pem",                  // macOS, Alpine
    "/etc/pki/tls/certs/ca-bundle.crt",   // older Fedora and RHEL
};
constexpr std::string_view kBegin = "-----BEGIN CERTIFICATE-----";
constexpr std::string_view kEnd = "-----END CERTIFICATE-----";
constexpr unsigned kSextetBits = 6;
constexpr unsigned kByteBits = 8;

std::optional<unsigned> sextet(char c) {
  if (c >= 'A' && c <= 'Z') {
    return c - 'A';
  }
  if (c >= 'a' && c <= 'z') {
    return c - 'a' + 26;
  }
  if (c >= '0' && c <= '9') {
    return c - '0' + 52;
  }
  if (c == '+') {
    return 62;
  }
  if (c == '/') {
    return 63;
  }
  return std::nullopt;
}

// Base64 text as bytes; line breaks and padding carry no bits.
std::vector<std::uint8_t> decoded(std::string_view text) {
  std::vector<std::uint8_t> bytes;
  unsigned bits = 0;
  unsigned held = 0;
  for (const char c : text) {
    const auto value = sextet(c);
    if (!value) {
      continue;
    }
    bits = (bits << kSextetBits) | *value;
    held += kSextetBits;
    if (held >= kByteBits) {
      held -= kByteBits;
      bytes.push_back(static_cast<std::uint8_t>(bits >> held));
    }
  }
  return bytes;
}

} // namespace

std::vector<std::vector<std::uint8_t>> host_trust_roots() {
  std::vector<std::vector<std::uint8_t>> roots;
  for (const std::string_view bundle : kBundles) {
    std::ifstream file{std::filesystem::path(bundle)};
    if (!file) {
      continue;
    }
    const std::string text{std::istreambuf_iterator<char>(file), {}};
    std::size_t start = text.find(kBegin);
    while (start != std::string::npos) {
      start += kBegin.size();
      const std::size_t end = text.find(kEnd, start);
      if (end == std::string::npos) {
        break;
      }
      roots.push_back(decoded(std::string_view(text).substr(start, end - start)));
      start = text.find(kBegin, end);
    }
    lucent::info("security", "{} trust roots from {}", roots.size(), bundle);
    return roots;
  }
  lucent::warn("security", "no CA bundle found; the guest's ROOT store is empty");
  return roots;
}

} // namespace win32guest::security
