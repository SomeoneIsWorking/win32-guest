#include "win32guest/dinput/mouse_format.hpp"

#include "win32guest/com/guid.hpp"

#include <vector>

namespace win32guest::dinput {
namespace {

constexpr std::uint32_t kDataFormatBytes = 24;
constexpr std::uint32_t kObjectFormatBytes = 16;
constexpr std::uint32_t kAbsoluteAxisFlag = 0x1;
constexpr std::uint32_t kRelativeAxisFlag = 0x2;
constexpr std::uint32_t kRelativeAxis = 0x1;
constexpr std::uint32_t kPushButton = 0x4;
constexpr std::uint32_t kTypeMask = 0xff;
constexpr std::uint32_t kAnyInstance = 0xffff;
constexpr std::uint32_t kOptional = 0x80000000;

constexpr com::Guid kXAxis = com::guid("A36D02E0-C9F3-11CF-BFC7-444553540000");
constexpr com::Guid kYAxis = com::guid("A36D02E1-C9F3-11CF-BFC7-444553540000");
constexpr com::Guid kZAxis = com::guid("A36D02E2-C9F3-11CF-BFC7-444553540000");
constexpr com::Guid kButton = com::guid("A36D02F0-C9F3-11CF-BFC7-444553540000");

// One mouse object as DirectInput enumerates it.
struct DeviceObject {
  com::Guid guid;
  std::uint32_t type;
  std::uint32_t instance;
};

std::vector<DeviceObject> mouse_objects() {
  std::vector<DeviceObject> objects{{kXAxis, kRelativeAxis, 0}, {kYAxis, kRelativeAxis, 1}, {kZAxis, kRelativeAxis, 2}};
  for (std::uint32_t button = 0; button < kMouseButtons; ++button) {
    objects.push_back({kButton, kPushButton, button});
  }
  return objects;
}

// The `N` dwords at `address`; empty when any is unmapped.
template <std::size_t N>
std::optional<std::array<std::uint32_t, N>> load_dwords(const memory::AddressSpace &memory, std::uint32_t address) {
  std::array<std::uint32_t, N> words{};
  for (std::size_t i = 0; i < N; ++i) {
    const std::optional<std::uint32_t> word = memory.read32(address + static_cast<std::uint32_t>(i * 4));
    if (!word) {
      return std::nullopt;
    }
    words.at(i) = *word;
  }
  return words;
}

} // namespace

std::optional<MouseFormat> load_mouse_format(const memory::AddressSpace &memory, std::uint32_t address) {
  const auto header = load_dwords<kDataFormatBytes / 4>(memory, address);
  if (!header) {
    return std::nullopt;
  }
  const auto [size, object_size, flags, data_size, count, objects] = *header;
  if (size != kDataFormatBytes || object_size != kObjectFormatBytes ||
      (flags & (kAbsoluteAxisFlag | kRelativeAxisFlag)) == (kAbsoluteAxisFlag | kRelativeAxisFlag)) {
    return std::nullopt;
  }
  MouseFormat format{
      .axes = {}, .buttons = {}, .absolute_axes = (flags & kAbsoluteAxisFlag) != 0, .data_size = data_size};
  const std::vector<DeviceObject> device = mouse_objects();
  std::vector<bool> taken(device.size(), false);
  for (std::uint32_t index = 0; index < count; ++index) {
    const auto entry = load_dwords<kObjectFormatBytes / 4>(memory, objects + index * kObjectFormatBytes);
    if (!entry) {
      return std::nullopt;
    }
    const auto [guid_address, offset, type, object_flags] = *entry;
    static_cast<void>(object_flags);
    std::optional<com::Guid> guid;
    if (guid_address != 0) {
      guid = com::load_guid(memory, guid_address);
      if (!guid) {
        return std::nullopt;
      }
    }
    const std::uint32_t instance = (type >> 8) & kAnyInstance;
    std::optional<std::size_t> match;
    for (std::size_t candidate = 0; candidate < device.size() && !match; ++candidate) {
      const DeviceObject &object = device.at(candidate);
      if (!taken.at(candidate) && (!guid || *guid == object.guid) && (type & kTypeMask & object.type) != 0 &&
          (instance == kAnyInstance || instance == object.instance)) {
        match = candidate;
      }
    }
    if (!match) {
      if ((type & kOptional) == 0) {
        return std::nullopt;
      }
      continue;
    }
    const bool button = device.at(*match).type == kPushButton;
    if (offset + (button ? 1 : 4) > data_size) {
      return std::nullopt;
    }
    taken.at(*match) = true;
    const std::uint32_t object_instance = device.at(*match).instance;
    if (button) {
      format.buttons.at(object_instance) = offset;
    } else {
      format.axes.at(object_instance) = offset;
    }
  }
  return format;
}

} // namespace win32guest::dinput
