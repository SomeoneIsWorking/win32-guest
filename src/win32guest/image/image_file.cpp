#include "win32guest/image/image_file.hpp"

#include <fstream>
#include <stdexcept>
#include <string>

namespace win32guest::image {

ImageFile::ImageFile(const std::filesystem::path &path) : path_(path) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in) {
    throw std::runtime_error(path.string() + ": cannot open");
  }
  bytes_.resize(static_cast<std::size_t>(in.tellg()));
  in.seekg(0);
  if (!in.read(reinterpret_cast<char *>(bytes_.data()), static_cast<std::streamsize>(bytes_.size()))) {
    throw std::runtime_error(path.string() + ": short read");
  }
  const X86pPeStatus status = x86p_pe_parse(bytes_.data(), bytes_.size(), &headers_);
  if (status != kX86pPeOk) {
    throw std::runtime_error(path.string() + ": " + x86p_pe_status_name(status));
  }
}

} // namespace win32guest::image
