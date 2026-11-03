#pragma once

#include "win32guest/image/image_file.hpp"
#include "win32guest/memory/address_space.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace win32guest::image {

struct Import {
  std::string dll;
  std::string symbol; // empty when imported by ordinal
  std::uint16_t ordinal = 0;
  std::uint32_t slot = 0; // guest address of the IAT entry
  bool delay_loaded = false;
};

// A resource type or name: an integer ID (MAKEINTRESOURCE) or a name.
using ResourceKey = std::variant<std::uint16_t, std::u16string>;

struct ExportTarget {
  std::uint32_t address = 0; // zero for a forwarder
  std::string forwarder;     // "DLL.Symbol" or "DLL.#ordinal"
};

// A PE32 image placed in guest memory at its preferred base, or relocated into the floating range
// when that is taken. Import and export tables are read back from guest memory through x86port.
class MappedImage {
public:
  // Throws std::runtime_error when the image cannot be placed or its tables are malformed.
  MappedImage(const ImageFile &file, memory::AddressSpace &space);

  [[nodiscard]] const std::string &name() const {
    return name_;
  }
  [[nodiscard]] const std::filesystem::path &host_path() const {
    return host_path_;
  }
  [[nodiscard]] std::uint32_t base() const {
    return base_;
  }
  [[nodiscard]] std::uint32_t preferred_base() const {
    return headers_.image_base;
  }
  [[nodiscard]] std::uint32_t size() const {
    return headers_.size_of_image;
  }
  // Zero when the image has no entry point.
  [[nodiscard]] std::uint32_t entry() const {
    return headers_.entry_rva == 0 ? 0 : base_ + headers_.entry_rva;
  }

  [[nodiscard]] const std::vector<Import> &imports() const {
    return imports_;
  }
  // The static TLS directory, when the image has one.
  [[nodiscard]] const std::optional<X86pPeTls> &tls() const {
    return tls_;
  }
  [[nodiscard]] std::optional<ExportTarget> find_export(std::string_view symbol) const;
  [[nodiscard]] std::optional<ExportTarget> find_export(std::uint16_t ordinal) const;
  // FindResource's lookup; empty when the image has no such resource. Throws std::runtime_error
  // for a malformed resource tree.
  [[nodiscard]] std::optional<X86pPeResource> find_resource(const ResourceKey &type, const ResourceKey &name) const;
  // The resource whose data entry (HRSRC) is `entry`; empty when it is not one of this image's.
  [[nodiscard]] std::optional<X86pPeResource> resource_at(std::uint32_t entry) const;

private:
  [[nodiscard]] std::optional<ExportTarget> export_result(X86pPeStatus status, const X86pPeExport &found) const;

  const X86pMem &memory_;
  std::string name_;
  std::filesystem::path host_path_;
  X86pPeHeaders headers_;
  std::uint32_t base_ = 0;
  std::vector<Import> imports_;
  std::optional<X86pPeTls> tls_;
};

} // namespace win32guest::image
