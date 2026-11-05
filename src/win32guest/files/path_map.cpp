#include "win32guest/files/path_map.hpp"

#include <lucent/text.h>

#include <cctype>
#include <system_error>

namespace win32guest::files {
namespace {

// Splits on both separators and drops empty and "." components.
std::vector<std::string> components(std::string_view path) {
  std::vector<std::string> out;
  std::string part;
  for (const char c : path) {
    if (c == '\\' || c == '/') {
      if (!part.empty() && part != ".") {
        out.push_back(part);
      }
      part.clear();
    } else {
      part.push_back(c);
    }
  }
  if (!part.empty() && part != ".") {
    out.push_back(part);
  }
  return out;
}

std::filesystem::path match(const std::filesystem::path &directory, const std::string &component) {
  std::error_code error;
  std::filesystem::path exact = directory / component;
  if (std::filesystem::exists(exact, error)) {
    return exact;
  }
  for (const auto &entry : std::filesystem::directory_iterator(directory, error)) {
    if (lucent::text::ascii_iequals(entry.path().filename().string(), component)) {
      return entry.path();
    }
  }
  return exact;
}

} // namespace

PathMap::PathMap(std::vector<Mount> mounts) : mounts_(std::move(mounts)) {}

std::optional<HostPath> PathMap::host_path(std::string_view guest) const {
  const std::vector<std::string> parts = components(guest);
  for (const Mount &mount : mounts_) {
    const std::vector<std::string> root = components(mount.guest_root);
    if (parts.size() < root.size()) {
      continue;
    }
    bool inside = true;
    for (std::size_t i = 0; i < root.size() && inside; ++i) {
      inside = lucent::text::ascii_iequals(parts[i], root[i]);
    }
    if (!inside) {
      continue;
    }
    std::vector<std::filesystem::path> stack{mount.host_root};
    for (std::size_t i = root.size(); i < parts.size(); ++i) {
      if (parts[i] == "..") {
        if (stack.size() > 1) {
          stack.pop_back();
        }
      } else {
        stack.push_back(match(stack.back(), parts[i]));
      }
    }
    return HostPath{stack.back(), mount.writable};
  }
  return std::nullopt;
}

std::uint32_t PathMap::drives() const {
  std::uint32_t found = 0;
  for (const Mount &mount : mounts_) {
    found |= 1U << (std::toupper(static_cast<unsigned char>(mount.guest_root.front())) - 'A');
  }
  return found;
}

std::optional<std::string> PathMap::guest_path(const std::filesystem::path &host) const {
  const std::filesystem::path normal = std::filesystem::absolute(host).lexically_normal();
  for (const Mount &mount : mounts_) {
    const std::filesystem::path relative = normal.lexically_relative(mount.host_root.lexically_normal());
    if (relative.empty() || *relative.begin() == "..") {
      continue;
    }
    std::string out = mount.guest_root;
    for (const auto &part : relative) {
      if (part != ".") {
        out += "\\" + part.string();
      }
    }
    return out;
  }
  return std::nullopt;
}

} // namespace win32guest::files
