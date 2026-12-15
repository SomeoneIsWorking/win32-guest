#pragma once

#include <cstdint>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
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
// Directory listings for those matches are kept while the directory's modification time stays
// the same, so repeated lookups of missing files do not re-read their directory.
class PathMap {
public:
  explicit PathMap(std::vector<Mount> mounts);

  // The host path a guest path names, its existing components matched case-insensitively; empty
  // when no mount holds it. A missing final component is kept as written, so files can be created.
  [[nodiscard]] std::optional<HostPath> host_path(std::string_view guest) const;
  [[nodiscard]] std::optional<std::string> guest_path(const std::filesystem::path &host) const;
  // Whether `guest` names a directory above a mount's root, as `C:\` and `C:\Users` are above
  // `C:\Users\Player`. Windows has those directories, so the guest sees them as existing and
  // read-only, holding nothing but the way down to the mount.
  [[nodiscard]] bool above_mount(std::string_view guest) const;
  // The drive letters a mount sits on, as GetLogicalDrives: bit 0 is A.
  [[nodiscard]] std::uint32_t drives() const;

private:
  // A host directory's entry names by their lower-case form, read at `read` while its
  // modification time was `modified`.
  struct Listing {
    std::timespec modified;
    std::timespec read;
    std::unordered_map<std::string, std::string> names;
  };

  // The host entry in `directory` named `component` in any case, or nothing when there is none
  // or `directory` is missing.
  std::optional<std::filesystem::path> match(const std::filesystem::path &directory,
                                             const std::string &component) const;

  std::vector<Mount> mounts_;
  mutable std::mutex listings_mutex_;
  mutable std::unordered_map<std::string, Listing> listings_;
};

} // namespace win32guest::files
