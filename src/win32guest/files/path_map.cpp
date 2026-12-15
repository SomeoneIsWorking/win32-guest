#include "win32guest/files/path_map.hpp"

#include <lucent/log.h>
#include <lucent/text.h>

#include <cctype>
#include <sys/stat.h>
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

// A listing read within this long after its directory last changed may miss a change made in the
// same timestamp tick, so it is read again on the next lookup instead of kept.
constexpr std::time_t kSettledSeconds = 2;

bool same_time(const std::timespec &left, const std::timespec &right) {
  return left.tv_sec == right.tv_sec && left.tv_nsec == right.tv_nsec;
}

} // namespace

PathMap::PathMap(std::vector<Mount> mounts) : mounts_(std::move(mounts)) {}

std::optional<std::filesystem::path> PathMap::match(const std::filesystem::path &directory,
                                                    const std::string &component) const {
  struct stat status{};
  if (::stat(directory.c_str(), &status) != 0 || !S_ISDIR(status.st_mode)) {
    return std::nullopt;
  }
  const std::lock_guard lock(listings_mutex_);
  Listing &listing = listings_[directory.native()];
  const bool settled = listing.read.tv_sec - status.st_mtim.tv_sec >= kSettledSeconds;
  if (!settled || !same_time(listing.modified, status.st_mtim)) {
    listing.modified = status.st_mtim;
    std::timespec_get(&listing.read, TIME_UTC);
    listing.names.clear();
    std::error_code error;
    for (const auto &entry : std::filesystem::directory_iterator(directory, error)) {
      std::string name = entry.path().filename().string();
      listing.names.try_emplace(lucent::text::ascii_lower(name), std::move(name));
    }
  }
  const auto found = listing.names.find(lucent::text::ascii_lower(component));
  if (found == listing.names.end()) {
    return std::nullopt;
  }
  return directory / found->second;
}

std::optional<HostPath> PathMap::host_path(std::string_view guest) const {
  lucent::debug("paths", "host path for {}", guest);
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
    // ".." is lexical, as on Windows, and stops at the mount's root.
    std::vector<const std::string *> below;
    for (std::size_t i = root.size(); i < parts.size(); ++i) {
      if (parts[i] != "..") {
        below.push_back(&parts[i]);
      } else if (!below.empty()) {
        below.pop_back();
      }
    }
    // Each component is matched in its directory until one is missing; nothing under a missing
    // component exists, so the rest are kept as written.
    std::filesystem::path path = mount.host_root;
    bool present = true;
    for (const std::string *component : below) {
      std::filesystem::path exact = path / *component;
      struct stat status{};
      if (present && ::stat(exact.c_str(), &status) != 0) {
        if (auto found = match(path, *component)) {
          exact = std::move(*found);
        } else {
          present = false;
        }
      }
      path = std::move(exact);
    }
    return HostPath{std::move(path), mount.writable};
  }
  return std::nullopt;
}

bool PathMap::above_mount(std::string_view guest) const {
  const std::vector<std::string> parts = components(guest);
  if (parts.empty()) {
    return false;
  }
  for (const Mount &mount : mounts_) {
    const std::vector<std::string> root = components(mount.guest_root);
    if (parts.size() >= root.size()) {
      continue;
    }
    bool inside = true;
    for (std::size_t i = 0; i < parts.size() && inside; ++i) {
      inside = lucent::text::ascii_iequals(parts[i], root[i]);
    }
    if (inside) {
      return true;
    }
  }
  return false;
}

std::uint32_t PathMap::drives() const {
  std::uint32_t found = 0;
  for (const Mount &mount : mounts_) {
    found |= 1U << static_cast<unsigned>(std::toupper(static_cast<unsigned char>(mount.guest_root.front())) - 'A');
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
