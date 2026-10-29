#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace win32guest::process {

// The guest's environment variables, names compared case-insensitively as on Windows. Values are
// host UTF-8; services convert at the boundary.
class Environment {
public:
  // A Windows user session's standard variables, then `overrides` on top.
  explicit Environment(const std::vector<std::pair<std::string, std::string>> &overrides);

  [[nodiscard]] std::optional<std::string> get(std::string_view name) const;
  // An empty optional value removes the variable.
  void set(std::string_view name, std::optional<std::string> value);
  // Each "NAME=value" in Windows order.
  [[nodiscard]] std::vector<std::string> entries() const;

private:
  struct Caseless {
    using is_transparent = void;
    bool operator()(std::string_view left, std::string_view right) const;
  };

  std::map<std::string, std::string, Caseless> variables_;
};

} // namespace win32guest::process
