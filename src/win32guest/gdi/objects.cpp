#include "win32guest/gdi/objects.hpp"

namespace win32guest::gdi {

std::uint32_t GdiHandles::insert(std::shared_ptr<GdiObject> object) {
  const std::uint32_t handle = next_;
  next_ += kHandleStride;
  objects_.emplace(handle, std::move(object));
  return handle;
}

std::shared_ptr<GdiObject> GdiHandles::object(std::uint32_t handle) const {
  const auto found = objects_.find(handle);
  return found == objects_.end() ? nullptr : found->second;
}

bool GdiHandles::remove(std::uint32_t handle) {
  return objects_.erase(handle) != 0;
}

std::uint32_t GdiHandles::stock(std::uint32_t index) {
  const auto found = stock_.find(index);
  if (found != stock_.end()) {
    return found->second;
  }
  const std::uint32_t handle = insert(std::make_shared<StockObject>());
  stock_.emplace(index, handle);
  return handle;
}

std::uint32_t GdiHandles::dib_heap(memory::GuestHeaps &heaps) {
  if (!dib_heap_) {
    dib_heap_ = heaps.create();
  }
  return *dib_heap_;
}

} // namespace win32guest::gdi
