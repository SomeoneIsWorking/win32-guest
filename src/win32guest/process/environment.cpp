#include "win32guest/process/environment.hpp"

#include <format>
#include <lucent/text.h>

#include <algorithm>

namespace win32guest::process {

bool Environment::Caseless::operator()(std::string_view left, std::string_view right) const {
  return lucent::text::ascii_lower(left) < lucent::text::ascii_lower(right);
}

Environment::Environment(const std::vector<std::pair<std::string, std::string>> &overrides) {
  const std::vector<std::pair<std::string, std::string>> standard{
      {"ALLUSERSPROFILE", "C:\\ProgramData"},
      {"APPDATA", "C:\\Users\\Player\\AppData\\Roaming"},
      {"CommonProgramFiles", "C:\\Program Files (x86)\\Common Files"},
      {"COMPUTERNAME", "GUEST"},
      {"HOMEDRIVE", "C:"},
      {"HOMEPATH", "\\Users\\Player"},
      {"LOCALAPPDATA", "C:\\Users\\Player\\AppData\\Local"},
      {"NUMBER_OF_PROCESSORS", "1"},
      {"OS", "Windows_NT"},
      {"Path", "C:\\Windows\\system32;C:\\Windows"},
      {"PROCESSOR_ARCHITECTURE", "x86"},
      {"ProgramData", "C:\\ProgramData"},
      {"ProgramFiles", "C:\\Program Files (x86)"},
      {"PUBLIC", "C:\\Users\\Public"},
      {"SystemDrive", "C:"},
      {"SystemRoot", "C:\\Windows"},
      {"TEMP", "C:\\Users\\Player\\AppData\\Local\\Temp"},
      {"TMP", "C:\\Users\\Player\\AppData\\Local\\Temp"},
      {"USERNAME", "Player"},
      {"USERPROFILE", "C:\\Users\\Player"},
      {"windir", "C:\\Windows"},
  };
  for (const auto &[name, value] : standard) {
    variables_.insert_or_assign(name, value);
  }
  for (const auto &[name, value] : overrides) {
    variables_.insert_or_assign(name, value);
  }
}

std::optional<std::string> Environment::get(std::string_view name) const {
  if (auto found = variables_.find(name); found != variables_.end()) {
    return found->second;
  }
  return std::nullopt;
}

void Environment::set(std::string_view name, std::optional<std::string> value) {
  if (!value) {
    if (auto found = variables_.find(name); found != variables_.end()) {
      variables_.erase(found);
    }
    return;
  }
  if (auto found = variables_.find(name); found != variables_.end()) {
    found->second = std::move(*value);
    return;
  }
  variables_.emplace(std::string(name), std::move(*value));
}

std::vector<std::string> Environment::entries() const {
  std::vector<std::string> out;
  out.reserve(variables_.size());
  for (const auto &[name, value] : variables_) {
    out.push_back(std::format("{}={}", name, value));
  }
  return out;
}

} // namespace win32guest::process
