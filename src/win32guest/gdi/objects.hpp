#pragma once

#include "win32guest/memory/guest_heaps.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

namespace win32guest::gdi {

// Anything an HGDIOBJ or HDC names.
class GdiObject {
public:
  GdiObject() = default;
  GdiObject(const GdiObject &) = delete;
  GdiObject &operator=(const GdiObject &) = delete;
  GdiObject(GdiObject &&) = delete;
  GdiObject &operator=(GdiObject &&) = delete;
  virtual ~GdiObject() = default;
};

// LOGFONT, its face name as UTF-8.
struct LogFont {
  std::int32_t height;
  std::int32_t width;
  std::int32_t escapement;
  std::int32_t orientation;
  std::int32_t weight;
  std::uint8_t italic;
  std::uint8_t underline;
  std::uint8_t strike_out;
  std::uint8_t charset;
  std::uint8_t out_precision;
  std::uint8_t clip_precision;
  std::uint8_t quality;
  std::uint8_t pitch_and_family;
  std::string face;
};

class Font final : public GdiObject {
public:
  explicit Font(LogFont logical) : logical_(std::move(logical)) {}
  [[nodiscard]] const LogFont &logical() const {
    return logical_;
  }

private:
  LogFont logical_;
};

// A DIB section: its pixels live in guest memory, where the guest reads and writes them.
class Bitmap final : public GdiObject {
public:
  struct Layout {
    std::int32_t width;
    std::int32_t height;
    std::uint16_t bits_per_pixel;
    std::uint32_t stride;
    std::uint32_t pixels;
  };
  explicit Bitmap(Layout layout) : layout_(layout) {}
  [[nodiscard]] const Layout &layout() const {
    return layout_;
  }

private:
  Layout layout_;
};

// A stock object, which no guest call deletes.
class StockObject final : public GdiObject {};

// What a DC has selected and its text state; the selections are GDI handles.
class DeviceContext final : public GdiObject {
public:
  std::uint32_t font = 0;
  std::uint32_t bitmap = 0;
  std::uint32_t brush = 0;
  std::uint32_t pen = 0;
  std::uint32_t text_color = 0;
  std::uint32_t background_color = 0xffffff;
  std::uint32_t background_mode = 2; // OPAQUE
  std::uint32_t map_mode = 1;        // MM_TEXT
  std::uint32_t text_align = 0;
};

// The process's GDI handles, a namespace apart from kernel and USER handles. Used under the guest
// lock.
class GdiHandles {
public:
  std::uint32_t insert(std::shared_ptr<GdiObject> object);
  // Null for a removed or unknown handle.
  [[nodiscard]] std::shared_ptr<GdiObject> object(std::uint32_t handle) const;
  template <class T> [[nodiscard]] std::shared_ptr<T> get(std::uint32_t handle) const {
    return std::dynamic_pointer_cast<T>(object(handle));
  }
  bool remove(std::uint32_t handle);
  // GetStockObject's handle for `index`, made on first use.
  std::uint32_t stock(std::uint32_t index);
  // The guest heap DIB section pixels come from, made on first use.
  std::uint32_t dib_heap(memory::GuestHeaps &heaps);

private:
  static constexpr std::uint32_t kFirstHandle = 0x00050010;
  static constexpr std::uint32_t kHandleStride = 4;

  std::uint32_t next_ = kFirstHandle;
  std::unordered_map<std::uint32_t, std::shared_ptr<GdiObject>> objects_;
  std::unordered_map<std::uint32_t, std::uint32_t> stock_;
  std::optional<std::uint32_t> dib_heap_;
};

} // namespace win32guest::gdi
