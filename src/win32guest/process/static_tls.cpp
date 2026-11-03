#include "win32guest/process/static_tls.hpp"

#include <algorithm>
#include <stdexcept>

namespace win32guest::process {

StaticTls::StaticTls(const memory::AddressSpace &space, std::span<const image::MappedImage *const> images)
    : space_(space) {
  for (const image::MappedImage *image : images) {
    if (!image->tls()) {
      continue;
    }
    if (!space_.write32(image->tls()->index_slot, static_cast<std::uint32_t>(images_.size()))) {
      throw std::runtime_error(image->name() + ": TLS index slot is unmapped");
    }
    images_.push_back(image);
  }
}

bool StaticTls::covers(const image::MappedImage &image) const {
  return std::ranges::find(images_, &image) != images_.end();
}

std::uint32_t StaticTls::make_thread_array(memory::GuestHeaps &heaps) const {
  if (images_.empty()) {
    return 0;
  }
  const auto array = heaps.allocate(heaps.process_heap(), static_cast<std::uint32_t>(images_.size() * 4), true);
  if (!array) {
    throw std::runtime_error("no guest heap for a thread's TLS array");
  }
  for (std::size_t index = 0; index < images_.size(); ++index) {
    const auto &directory = images_[index]->tls();
    if (!directory) {
      throw std::logic_error(images_[index]->name() + ": indexed without a TLS directory");
    }
    const X86pPeTls &tls = *directory;
    const std::uint32_t initialised = tls.template_end - tls.template_start;
    const auto block = heaps.allocate(heaps.process_heap(), initialised + tls.zero_fill, true);
    std::vector<std::uint8_t> bytes(initialised);
    if (!block || !space_.read(tls.template_start, bytes) || !space_.write(*block, bytes) ||
        !space_.write32(*array + static_cast<std::uint32_t>(index * 4), *block)) {
      throw std::runtime_error(images_[index]->name() + ": cannot build a thread's TLS block");
    }
  }
  return *array;
}

std::vector<std::uint32_t> StaticTls::callbacks(const image::MappedImage &image) const {
  std::vector<std::uint32_t> found;
  if (!image.tls() || image.tls()->callbacks == 0) {
    return found;
  }
  for (std::uint32_t at = image.tls()->callbacks;; at += 4) {
    const auto callback = space_.read32(at);
    if (!callback) {
      throw std::runtime_error(image.name() + ": TLS callback array is unterminated");
    }
    if (*callback == 0) {
      return found;
    }
    found.push_back(*callback);
  }
}

} // namespace win32guest::process
