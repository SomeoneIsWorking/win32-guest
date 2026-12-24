#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace win32guest::d3d9 {

// The render, sampler and stream frequency states a device is known to have, so that setting one to what it is already
// costs no call: games set most of theirs before every draw. Every guest call that changes one comes through here, and
// whatever may change them unseen forgets them all. Kept for the device that last set one. A texture is known by the
// guest's pointer, which may stand for another object once any object is gone, so then no texture is.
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
  struct SamplerTexture {
    std::uint32_t sampler;
    std::uint32_t object; // the guest's pointer, 0 for none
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
    struct Bound {
      std::uint64_t object = 0;
      std::uint32_t releases = 0; // `released` as it was bound
    };
    std::array<Bound, kSamplers> texture{};
    std::atomic<std::uint32_t> released = 0; // objects gone; any thread may release one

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
    [[nodiscard]] bool texture_is(std::uint32_t owner, const SamplerTexture &which) const {
      const std::uint32_t place = sampler_place(which.sampler);
      return owner == device && place < kSamplers && texture[place].object == (kKnown | which.object) &&
             texture[place].releases == released.load(std::memory_order_acquire);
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

  void set_texture(std::uint32_t device, const SamplerTexture &which) {
    const std::uint32_t place = sampler_place(which.sampler);
    if (place < kSamplers && keeps(device)) {
      values_.texture[place] = {.object = kKnown | which.object,
                                .releases = values_.released.load(std::memory_order_acquire)};
    }
  }
  // An object is gone, and its guest pointer may come to stand for another.
  void released() {
    values_.released.fetch_add(1, std::memory_order_acq_rel);
  }

  void forget() {
    values_.device = 0;
    values_.render.fill(0);
    values_.sampler.fill(0);
    values_.frequency.fill(0);
    values_.texture.fill({});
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
