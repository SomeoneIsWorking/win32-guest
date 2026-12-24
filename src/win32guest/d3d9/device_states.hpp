#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace win32guest::d3d9 {

// The render, sampler and stream frequency states a device is known to have, so that setting one to what it is already
// costs no call: games set most of theirs before every draw. Every guest call that changes one comes through here, and
// whatever may change them unseen forgets them all. Kept for the device that last set one.
class DeviceStates {
public:
  static constexpr std::size_t kRenderStates = 256;
  static constexpr std::size_t kPixelSamplers = 16;
  static constexpr std::size_t kSamplers = kPixelSamplers + 5; // D3DDMAPSAMPLER and the vertex shader's four after them
  static constexpr std::size_t kSamplerStates = 16;
  static constexpr std::size_t kStreams = 16;

  struct SamplerState {
    std::uint32_t sampler;
    std::uint32_t state;
  };

  // A sampler's place among those kept; kSamplers or more for no sampler.
  static constexpr std::uint32_t sampler_place(std::uint32_t sampler) {
    constexpr std::uint32_t kDisplacementSampler = 256; // D3DDMAPSAMPLER
    if (sampler < kPixelSamplers) {
      return sampler;
    }
    return sampler >= kDisplacementSampler ? sampler - kDisplacementSampler + kPixelSamplers : kSamplers;
  }

  // A state's value once kKnown is set, for host code that asks before it calls (`device` first).
  static constexpr std::uint64_t kKnown = std::uint64_t{1} << 32U;
  struct Values {
    std::uint32_t device = 0; // the guest's pointer
    std::array<std::uint64_t, kRenderStates> render{};
    std::array<std::uint64_t, kSamplers * kSamplerStates> sampler{};
    std::array<std::uint64_t, kStreams> frequency{};

    // Whether the guest's `owner` has the state at `value` already.
    [[nodiscard]] bool render_is(std::uint32_t owner, std::uint32_t state, std::uint32_t value) const {
      return owner == device && state < kRenderStates && render[state] == (kKnown | value);
    }
    [[nodiscard]] bool sampler_is(std::uint32_t owner, const SamplerState &which, std::uint32_t value) const {
      const std::uint32_t place = sampler_place(which.sampler);
      return owner == device && place < kSamplers && which.state < kSamplerStates &&
             sampler[place * kSamplerStates + which.state] == (kKnown | value);
    }
    [[nodiscard]] bool frequency_is(std::uint32_t owner, std::uint32_t stream, std::uint32_t value) const {
      return owner == device && stream < kStreams && frequency[stream] == (kKnown | value);
    }
  };
  [[nodiscard]] const Values &values() const {
    return values_;
  }

  // The device has taken a state. None is kept while it records a state block.
  void set_render(std::uint32_t device, std::uint32_t state, std::uint32_t value) {
    if (state < kRenderStates && keeps(device)) {
      values_.render[state] = kKnown | value;
    }
  }
  void set_sampler(std::uint32_t device, const SamplerState &which, std::uint32_t value) {
    const std::uint32_t place = sampler_place(which.sampler);
    if (place < kSamplers && which.state < kSamplerStates && keeps(device)) {
      values_.sampler[place * kSamplerStates + which.state] = kKnown | value;
    }
  }
  void set_frequency(std::uint32_t device, std::uint32_t stream, std::uint32_t value) {
    if (stream < kStreams && keeps(device)) {
      values_.frequency[stream] = kKnown | value;
    }
  }

  void forget() {
    values_ = {};
  }
  void record(bool recording) {
    forget();
    recording_ = recording;
  }

private:
  bool keeps(std::uint32_t device) {
    if (recording_) {
      return false;
    }
    if (values_.device != device) {
      forget();
      values_.device = device;
    }
    return true;
  }

  Values values_;
  bool recording_ = false;
};

} // namespace win32guest::d3d9
