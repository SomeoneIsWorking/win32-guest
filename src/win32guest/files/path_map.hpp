#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace win32guest::files {

struct Mount {
  std::string guest_root; // "C:\\Game", no trailing separator
  std::filesystem::path host_root;
  // Whether the guest may create, change or remove anything under it.
  bool writable = false;
};

// A guest path's host path and whether its mount takes writes.
struct HostPath {
  std::filesystem::path path;
  bool writable;
};

// Guest Windows paths to host paths and back, through drive mounts. Guest paths compare
// case-insensitively, so a component is matched against the host directory whatever its case.
class PathMap {
public:
  explicit PathMap(std::vector<Mount> mounts);

  // The host path a guest path names, its existing components matched case-insensitively; empty
  // when no mount holds it. A missing final component is kept as written, so files can be created.
  [[nodiscard]] std::optional<HostPath> host_path(std::string_view guest) const;
  [[nodiscard]] std::optional<std::string> guest_path(const std::filesystem::path &host) const;
  // The drive letters a mount sits on, as GetLogicalDrives: bit 0 is A.
  [[nodiscard]] std::uint32_t drives() const;

private:
  std::vector<Mount> mounts_;
};

} // namespace win32guest::files
