#pragma once

#include "win32guest/memory/address_space.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace win32guest::dsound {

// How one sample of a wave format is stored.
enum class SampleType : std::uint8_t { Unsigned8, Signed16, Signed32, Float32 };

// A WAVEFORMATEX, or the WAVEFORMATEXTENSIBLE it begins, that the host can play: PCM at 8, 16 or
// 32 bits or IEEE float at 32, one to eight channels in the Windows speaker order.
struct WaveFormat {
  SampleType sample = SampleType::Signed16;
  std::uint16_t channels = 0;
  std::uint32_t rate = 0;          // frames a second
  std::uint16_t block_align = 0;   // bytes a frame
  std::vector<std::uint8_t> bytes; // the structure as the guest wrote it, for GetFormat
};

// The format at `address`; empty when it is unmapped or not one the host can play (24-bit PCM,
// compressed tags, a block size that does not match).
std::optional<WaveFormat> load_wave_format(const memory::AddressSpace &memory, std::uint32_t address);
// The WAVE_FORMAT_PCM format DirectSound's primary buffer starts with: 22050 Hz, 8-bit, stereo.
WaveFormat primary_start_format();

} // namespace win32guest::dsound
