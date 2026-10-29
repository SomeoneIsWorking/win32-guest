#include "win32guest/files/guest_path.hpp"

#include <vector>

namespace win32guest::files {

std::string full_path(std::string_view current, std::string_view path) {
  std::string joined;
  if (path.size() >= 2 && path[1] == ':') {
    joined = std::string(path);
  } else if (!path.empty() && (path[0] == '\\' || path[0] == '/')) {
    joined = std::string(current.substr(0, 2)) + std::string(path);
  } else {
    joined = std::string(current) + "\\" + std::string(path);
  }
  const bool trailing = !path.empty() && (path.back() == '\\' || path.back() == '/');
  std::vector<std::string> parts;
  std::string part;
  const auto flush = [&] {
    if (part == "..") {
      if (parts.size() > 1) {
        parts.pop_back();
      }
    } else if (!part.empty() && part != ".") {
      parts.push_back(part);
    }
    part.clear();
  };
  for (const char c : joined) {
    if (c == '\\' || c == '/') {
      flush();
    } else {
      part.push_back(c);
    }
  }
  flush();
  std::string out = parts.empty() ? std::string(current.substr(0, 2)) : parts.front();
  for (std::size_t i = 1; i < parts.size(); ++i) {
    out += "\\" + parts[i];
  }
  if (parts.size() <= 1 || trailing) {
    out += "\\";
  }
  return out;
}

} // namespace win32guest::files
