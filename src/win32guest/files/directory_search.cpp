#include "win32guest/files/directory_search.hpp"

#include <lucent/text.h>

#include <algorithm>
#include <system_error>

namespace win32guest::files {
namespace {

bool glob(std::string_view pattern, std::string_view name) {
  std::size_t p = 0;
  std::size_t n = 0;
  std::size_t star = std::string_view::npos;
  std::size_t resume = 0;
  while (n < name.size()) {
    if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == name[n])) {
      ++p;
      ++n;
    } else if (p < pattern.size() && pattern[p] == '*') {
      star = p++;
      resume = n;
    } else if (star != std::string_view::npos) {
      p = star + 1;
      n = ++resume;
    } else {
      return false;
    }
  }
  while (p < pattern.size() && pattern[p] == '*') {
    ++p;
  }
  return p == pattern.size();
}

} // namespace

WildcardPattern::WildcardPattern(std::string_view pattern) : pattern_(lucent::text::ascii_lower(pattern)) {}

bool WildcardPattern::matches(std::string_view name) const {
  const std::string lower_name = lucent::text::ascii_lower(name);
  if (glob(pattern_, lower_name)) {
    return true;
  }
  constexpr std::string_view kAnyExtension = ".*";
  return pattern_.ends_with(kAnyExtension) && lower_name.find('.') == std::string::npos &&
         glob(std::string_view(pattern_).substr(0, pattern_.size() - kAnyExtension.size()), lower_name);
}

DirectorySearch::Started
DirectorySearch::start(const std::filesystem::path &directory, std::string_view pattern, bool dots) {
  const WildcardPattern wildcard(pattern);
  std::vector<Entry> entries;
  const auto add = [&](std::string name, const std::filesystem::path &path) {
    if (!wildcard.matches(name)) {
      return;
    }
    HostFile::Stat stat{};
    if (HostFile::stat(path, stat) == 0) {
      entries.push_back({std::move(name), stat});
    }
  };
  std::error_code error;
  std::filesystem::directory_iterator listing(directory, error);
  if (error) {
    return {nullptr, error.value()};
  }
  if (dots) {
    add(".", directory);
    add("..", directory.parent_path());
  }
  const auto listed = static_cast<std::ptrdiff_t>(entries.size());
  for (const auto &entry : listing) {
    add(entry.path().filename().string(), entry.path());
  }
  std::sort(entries.begin() + listed, entries.end(), [](const Entry &left, const Entry &right) {
    return lucent::text::ascii_lower(left.name) < lucent::text::ascii_lower(right.name);
  });
  return {std::make_shared<DirectorySearch>(std::move(entries)), 0};
}

const DirectorySearch::Entry *DirectorySearch::next() {
  return next_ < entries_.size() ? &entries_[next_++] : nullptr;
}

} // namespace win32guest::files
