#pragma once

#include "win32guest/files/host_file.hpp"
#include "win32guest/kernel/kernel_object.hpp"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace win32guest::files {

// FindFirstFile's wildcard rule, ignoring case: '*' any run, '?' one character, and a pattern
// ending in ".*" also matching a name with no extension.
class WildcardPattern {
public:
  explicit WildcardPattern(std::string_view pattern);
  [[nodiscard]] bool matches(std::string_view name) const;

private:
  std::string pattern_; // lower case
};

// A FindFirstFile handle: the entries of one host directory that match a pattern, taken when the
// search starts, in NTFS's case-insensitive order.
class DirectorySearch final : public kernel::KernelObject {
public:
  struct Entry {
    std::string name;
    HostFile::Stat stat;
  };
  struct Started {
    std::shared_ptr<DirectorySearch> search; // null on failure
    int error = 0;                           // the host errno when the directory cannot be read
  };

  // `dots` adds "." and "..", which every directory but a drive root lists first.
  static Started start(const std::filesystem::path &directory, std::string_view pattern, bool dots);

  explicit DirectorySearch(std::vector<Entry> entries) : entries_(std::move(entries)) {}

  // The next entry, or empty when the search is done.
  [[nodiscard]] const Entry *next();

private:
  std::vector<Entry> entries_;
  std::size_t next_ = 0;
};

} // namespace win32guest::files
