#pragma once

#include "win32guest/image/mapped_image.hpp"
#include "win32guest/memory/address_space.hpp"
#include "win32guest/memory/guest_heaps.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace win32guest::process {

// Static TLS from the PE TLS directories of the images mapped at process start: each such image
// gets the next index, stored in its index slot, and every thread a TLS array
// (TEB.ThreadLocalStoragePointer) of one block per index, copied from the image's template.
class StaticTls {
public:
  // TEB offset of ThreadLocalStoragePointer.
  static constexpr std::uint32_t kTebPointer = 0x2c;

  StaticTls(const memory::AddressSpace &space, std::span<const image::MappedImage *const> images);

  // Whether `image` was given an index; a module loaded later cannot be.
  [[nodiscard]] bool covers(const image::MappedImage &image) const;
  // A new thread's TLS array, from the process heap; 0 when no image has static TLS.
  [[nodiscard]] std::uint32_t make_thread_array(memory::GuestHeaps &heaps) const;
  // The callbacks `image`'s directory lists now, in order.
  [[nodiscard]] std::vector<std::uint32_t> callbacks(const image::MappedImage &image) const;

private:
  const memory::AddressSpace &space_;
  std::vector<const image::MappedImage *> images_; // by index
};

} // namespace win32guest::process
