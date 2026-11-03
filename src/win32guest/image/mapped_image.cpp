#include "win32guest/image/mapped_image.hpp"

#include <stdexcept>

namespace win32guest::image {
namespace {

int collect(const X86pPeImport *import, void *user) {
  auto &imports = *static_cast<std::vector<Import> *>(user);
  imports.push_back({import->dll,
                     import->symbol != nullptr ? import->symbol : "",
                     import->ordinal,
                     import->slot,
                     import->delay_loaded != 0});
  return 1;
}

} // namespace

MappedImage::MappedImage(const ImageFile &file, memory::AddressSpace &space)
    : memory_(space.memory()), name_(file.path().filename().string()), host_path_(file.path()),
      headers_(file.headers()) {
  if (space.commit(headers_.image_base, headers_.size_of_image, memory::RegionType::Image)) {
    base_ = headers_.image_base;
  } else if (auto placed = space.commit_anywhere(headers_.size_of_image, memory::RegionType::Image)) {
    base_ = *placed;
  } else {
    throw std::runtime_error(name_ + ": no room for " + std::to_string(headers_.size_of_image) + " bytes of image");
  }
  const auto bytes = file.bytes();
  X86pPeStatus status = x86p_pe_map(&memory_, bytes.data(), bytes.size(), &headers_, base_);
  if (status != kX86pPeOk) {
    throw std::runtime_error(name_ + ": map: " + x86p_pe_status_name(status));
  }
  status = x86p_pe_imports(&memory_, base_, &headers_, collect, &imports_);
  if (status != kX86pPeOk) {
    throw std::runtime_error(name_ + ": imports: " + x86p_pe_status_name(status));
  }
  X86pPeTls tls;
  status = x86p_pe_tls(&memory_, base_, &headers_, &tls);
  if (status == kX86pPeOk) {
    tls_ = tls;
  } else if (status != kX86pPeNotFound) {
    throw std::runtime_error(name_ + ": TLS directory: " + x86p_pe_status_name(status));
  }
}

std::optional<ExportTarget> MappedImage::export_result(X86pPeStatus status, const X86pPeExport &found) const {
  if (status == kX86pPeNotFound) {
    return std::nullopt;
  }
  if (status != kX86pPeOk) {
    throw std::runtime_error(name_ + ": exports: " + x86p_pe_status_name(status));
  }
  return ExportTarget{found.address, found.forwarder};
}

std::optional<ExportTarget> MappedImage::find_export(std::string_view symbol) const {
  X86pPeExport found;
  const std::string name(symbol);
  return export_result(x86p_pe_export_by_name(&memory_, base_, &headers_, name.c_str(), &found), found);
}

std::optional<ExportTarget> MappedImage::find_export(std::uint16_t ordinal) const {
  X86pPeExport found;
  return export_result(x86p_pe_export_by_ordinal(&memory_, base_, &headers_, ordinal, &found), found);
}

namespace {

// The x86port key for `key`; `name` holds the terminated name it points into.
X86pPeResourceKey pe_key(const ResourceKey &key, std::vector<std::uint16_t> &name) {
  if (const auto *id = std::get_if<std::uint16_t>(&key)) {
    return {*id, nullptr};
  }
  const std::u16string &text = std::get<std::u16string>(key);
  name.assign(text.begin(), text.end());
  name.push_back(0);
  return {0, name.data()};
}

} // namespace

std::optional<X86pPeResource> MappedImage::find_resource(const ResourceKey &type, const ResourceKey &name) const {
  std::vector<std::uint16_t> type_name;
  std::vector<std::uint16_t> resource_name;
  X86pPeResource found;
  const X86pPeStatus status =
      x86p_pe_resource(&memory_, base_, &headers_, pe_key(type, type_name), pe_key(name, resource_name), &found);
  if (status == kX86pPeNotFound) {
    return std::nullopt;
  }
  if (status != kX86pPeOk) {
    throw std::runtime_error(name_ + ": resource tree: " + x86p_pe_status_name(status));
  }
  return found;
}

std::optional<X86pPeResource> MappedImage::resource_at(std::uint32_t entry) const {
  X86pPeResource found;
  if (x86p_pe_resource_at(&memory_, base_, &headers_, entry, &found) != kX86pPeOk) {
    return std::nullopt;
  }
  return found;
}

} // namespace win32guest::image
