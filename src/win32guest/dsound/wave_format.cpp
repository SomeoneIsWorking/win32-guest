#include "win32guest/dsound/wave_format.hpp"

#include "win32guest/com/guid.hpp"

#include <algorithm>
#include <array>
#include <span>

namespace win32guest::dsound {
namespace {

constexpr std::uint16_t kTagPcm = 1;   // WAVE_FORMAT_PCM
constexpr std::uint16_t kTagFloat = 3; // WAVE_FORMAT_IEEE_FLOAT
constexpr std::uint16_t kTagExtensible = 0xfffe;
constexpr std::uint32_t kHeaderBytes = 18;    // WAVEFORMATEX up to and with cbSize
constexpr std::uint32_t kExtensionBytes = 22; // WAVEFORMATEXTENSIBLE's cbSize
constexpr std::uint32_t kSubFormatOffset = 24;
constexpr std::uint16_t kMostChannels = 8;
constexpr std::uint32_t kLowestRate = 100;     // DSBFREQUENCY_MIN
constexpr std::uint32_t kHighestRate = 200000; // DSBFREQUENCY_MAX

constexpr com::Guid kSubtypePcm = com::guid("00000001-0000-0010-8000-00AA00389B71");
constexpr com::Guid kSubtypeFloat = com::guid("00000003-0000-0010-8000-00AA00389B71");

std::uint16_t le16(std::span<const std::uint8_t> bytes, std::size_t at) {
  return static_cast<std::uint16_t>(static_cast<unsigned>(bytes[at]) | (static_cast<unsigned>(bytes[at + 1]) << 8U));
}

std::uint32_t le32(std::span<const std::uint8_t> bytes, std::size_t at) {
  return static_cast<std::uint32_t>(le16(bytes, at)) | (static_cast<std::uint32_t>(le16(bytes, at + 2)) << 16U);
}

void put16(std::vector<std::uint8_t> &bytes, std::size_t at, std::uint16_t value) {
  bytes[at] = static_cast<std::uint8_t>(value);
  bytes[at + 1] = static_cast<std::uint8_t>(value >> 8U);
}

void put32(std::vector<std::uint8_t> &bytes, std::size_t at, std::uint32_t value) {
  put16(bytes, at, static_cast<std::uint16_t>(value));
  put16(bytes, at + 2, static_cast<std::uint16_t>(value >> 16U));
}

std::optional<SampleType> sample_type(bool is_float, std::uint16_t bits) {
  if (is_float) {
    return bits == 32 ? std::optional(SampleType::Float32) : std::nullopt;
  }
  switch (bits) {
  case 8:
    return SampleType::Unsigned8;
  case 16:
    return SampleType::Signed16;
  case 32:
    return SampleType::Signed32;
  default:
    return std::nullopt;
  }
}

} // namespace

std::optional<WaveFormat> load_wave_format(const memory::AddressSpace &memory, std::uint32_t address) {
  std::vector<std::uint8_t> bytes(kHeaderBytes);
  if (address == 0 || !memory.read(address, bytes)) {
    return std::nullopt;
  }
  const std::uint16_t tag = le16(bytes, 0);
  const std::uint16_t extra = tag == kTagPcm ? 0 : le16(bytes, 16);
  if (tag == kTagExtensible && extra < kExtensionBytes) {
    return std::nullopt;
  }
  bytes.resize(kHeaderBytes + extra);
  if (!memory.read(address, bytes)) {
    return std::nullopt;
  }
  if (tag == kTagPcm) {
    put16(bytes, 16, 0); // a PCM format's cbSize is ignored
  }
  bool is_float = tag == kTagFloat;
  if (tag == kTagExtensible) {
    com::Guid subtype{};
    std::copy_n(bytes.begin() + kSubFormatOffset, subtype.size(), subtype.begin());
    if (subtype != kSubtypePcm && subtype != kSubtypeFloat) {
      return std::nullopt;
    }
    is_float = subtype == kSubtypeFloat;
  } else if (tag != kTagPcm && tag != kTagFloat) {
    return std::nullopt;
  }
  WaveFormat format;
  format.channels = le16(bytes, 2);
  format.rate = le32(bytes, 4);
  format.block_align = le16(bytes, 12);
  const std::uint16_t bits = le16(bytes, 14);
  const std::optional<SampleType> sample = sample_type(is_float, bits);
  if (!sample || format.channels == 0 || format.channels > kMostChannels || format.rate < kLowestRate ||
      format.rate > kHighestRate || format.block_align != format.channels * (bits / 8)) {
    return std::nullopt;
  }
  format.sample = *sample;
  format.bytes = std::move(bytes);
  return format;
}

WaveFormat primary_start_format() {
  constexpr std::uint16_t channels = 2;
  constexpr std::uint32_t rate = 22050;
  constexpr std::uint16_t bits = 8;
  WaveFormat format;
  format.sample = bits == 8 ? SampleType::Unsigned8 : SampleType::Signed16;
  format.channels = channels;
  format.rate = rate;
  format.block_align = static_cast<std::uint16_t>(channels * (bits / 8));
  format.bytes.assign(kHeaderBytes, 0);
  put16(format.bytes, 0, kTagPcm);
  put16(format.bytes, 2, channels);
  put32(format.bytes, 4, rate);
  put32(format.bytes, 8, rate * format.block_align);
  put16(format.bytes, 12, format.block_align);
  put16(format.bytes, 14, bits);
  return format;
}

} // namespace win32guest::dsound
