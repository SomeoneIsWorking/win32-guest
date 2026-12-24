#pragma once

#include <filesystem>
#include <string>

namespace win32guest::gdi {

struct HostFont {
  std::string family;
  bool bold;
  bool italic;
};

// The host's font file closest to `font`, through fontconfig or Android's font matcher. Empty if the host has none.
std::filesystem::path host_font_file(const HostFont &font);

} // namespace win32guest::gdi
