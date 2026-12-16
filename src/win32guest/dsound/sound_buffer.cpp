#include "win32guest/dsound/sound_buffer.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>

namespace win32guest::dsound {
namespace {

// How many seconds of played audio each `audio` line reports.
constexpr std::uint64_t kReportSeconds = 5;
// DirectSound volume is in hundredths of a decibel; amplitude gain is 10^(dB / 20).
constexpr double kHundredthsPerDecade = 2000.0;

SDL_AudioFormat sdl_format(SampleType sample) {
  switch (sample) {
  case SampleType::Unsigned8:
    return SDL_AUDIO_U8;
  case SampleType::Signed16:
    return SDL_AUDIO_S16LE;
  case SampleType::Signed32:
    return SDL_AUDIO_S32LE;
  case SampleType::Float32:
    return SDL_AUDIO_F32LE;
  }
  return SDL_AUDIO_S16LE;
}

void SDLCALL feed_stream(void *buffer, SDL_AudioStream * /*stream*/, int additional, int /*total*/) {
  if (additional > 0) {
    static_cast<SoundBuffer *>(buffer)->feed(static_cast<std::uint32_t>(additional));
  }
}

// The largest sample magnitude in `frames`, full scale being 1.
double peak_of(SampleType sample, std::span<const std::uint8_t> frames) {
  double peak = 0.0;
  const auto widest = [&](auto zero, double scale) {
    using Sample = decltype(zero);
    for (std::size_t at = 0; at + sizeof(Sample) <= frames.size(); at += sizeof(Sample)) {
      Sample value{};
      std::memcpy(&value, frames.data() + at, sizeof(Sample));
      peak = std::max(peak, std::abs(static_cast<double>(value) - static_cast<double>(zero)) / scale);
    }
  };
  switch (sample) {
  case SampleType::Unsigned8:
    widest(std::uint8_t{128}, 128.0);
    break;
  case SampleType::Signed16:
    widest(std::int16_t{0}, 32768.0);
    break;
  case SampleType::Signed32:
    widest(std::int32_t{0}, 2147483648.0);
    break;
  case SampleType::Float32:
    widest(0.0F, 1.0);
    break;
  }
  return peak;
}

// Multiplies channel `channel` of `frames`, interleaved in `format`, by `gain`, 0 to 1.
void scale_channel(const WaveFormat &format, std::uint32_t channel, std::span<std::uint8_t> frames, double gain) {
  const std::uint32_t channels = format.channels;
  const auto scale = [&](auto zero) {
    using Sample = decltype(zero);
    const std::size_t stride = sizeof(Sample) * channels;
    for (std::size_t at = sizeof(Sample) * channel; at + sizeof(Sample) <= frames.size(); at += stride) {
      Sample value{};
      std::memcpy(&value, frames.data() + at, sizeof(Sample));
      const double scaled = static_cast<double>(zero) + (static_cast<double>(value) - static_cast<double>(zero)) * gain;
      value = static_cast<Sample>(std::is_floating_point_v<Sample> ? scaled : std::round(scaled));
      std::memcpy(frames.data() + at, &value, sizeof(Sample));
    }
  };
  switch (format.sample) {
  case SampleType::Unsigned8:
    scale(std::uint8_t{128});
    break;
  case SampleType::Signed16:
    scale(std::int16_t{0});
    break;
  case SampleType::Signed32:
    scale(std::int32_t{0});
    break;
  case SampleType::Float32:
    scale(0.0F);
    break;
  }
}

double decibel_gain(std::int32_t hundredths) {
  return std::pow(10.0, hundredths / kHundredthsPerDecade);
}

} // namespace

SoundBuffer::SoundBuffer(std::shared_ptr<SoundOutput> output,
                         Memory memory,
                         std::uint32_t flags,
                         WaveFormat format,
                         const std::optional<std::filesystem::path> &dump)
    : output_(std::move(output)), memory_(memory), flags_(flags), format_(std::move(format)) {
  const SDL_AudioSpec spec{sdl_format(format_.sample), format_.channels, static_cast<int>(format_.rate)};
  stream_ = SDL_CreateAudioStream(&spec, nullptr);
  if (stream_ == nullptr) {
    throw std::runtime_error(std::string("create an SDL audio stream for a sound buffer: ") + SDL_GetError());
  }
  if (dump) {
    dump_ = std::make_unique<WaveDump>(*dump, format_);
    if (!dump_->is_open()) {
      lucent::warn("audio", "cannot write the audio dump {}", dump->string());
      dump_.reset();
    }
  }
  if (!SDL_SetAudioStreamGetCallback(stream_, feed_stream, this) || !SDL_BindAudioStream(output_->device(), stream_)) {
    const std::string error = SDL_GetError();
    SDL_DestroyAudioStream(stream_);
    throw std::runtime_error("bind a sound buffer's SDL audio stream: " + error);
  }
}

SoundBuffer::~SoundBuffer() {
  // Unbinds the stream; once it returns the audio thread no longer calls feed().
  SDL_DestroyAudioStream(stream_);
}

void SoundBuffer::play(bool looping) {
  const std::scoped_lock lock(state_mutex_);
  playing_ = true;
  looping_ = looping;
}

void SoundBuffer::stop() {
  {
    const std::scoped_lock lock(state_mutex_);
    playing_ = false;
  }
  static_cast<void>(SDL_ClearAudioStream(stream_));
}

std::uint32_t SoundBuffer::position() const {
  const std::scoped_lock lock(state_mutex_);
  return position_;
}

void SoundBuffer::set_position(std::uint32_t position) {
  {
    const std::scoped_lock lock(state_mutex_);
    position_ = position - position % format_.block_align;
  }
  static_cast<void>(SDL_ClearAudioStream(stream_));
}

bool SoundBuffer::playing() const {
  const std::scoped_lock lock(state_mutex_);
  return playing_;
}

bool SoundBuffer::looping() const {
  const std::scoped_lock lock(state_mutex_);
  return looping_;
}

void SoundBuffer::set_volume(std::int32_t volume) {
  volume_ = volume;
  static_cast<void>(SDL_SetAudioStreamGain(stream_, static_cast<float>(decibel_gain(volume))));
}

void SoundBuffer::set_pan(std::int32_t pan) {
  if (format_.channels < 2 && pan != 0) {
    throw std::runtime_error("panning a mono sound buffer (spreading it over two channels) is not modelled");
  }
  const std::scoped_lock lock(state_mutex_);
  pan_ = pan;
}

std::int32_t SoundBuffer::pan() const {
  const std::scoped_lock lock(state_mutex_);
  return pan_;
}

void SoundBuffer::set_frequency(std::uint32_t frequency) {
  frequency_ = frequency;
  static_cast<void>(SDL_SetAudioStreamFrequencyRatio(
      stream_, static_cast<float>(this->frequency()) / static_cast<float>(format_.rate)));
}

void SoundBuffer::feed(std::uint32_t bytes) {
  ++requests_;
  const std::uint32_t align = format_.block_align;
  std::uint32_t wanted = std::min((bytes + align - 1) / align * align, memory_.bytes);
  scratch_.clear();
  std::int32_t pan = 0;
  {
    const std::scoped_lock lock(state_mutex_);
    pan = pan_;
    while (playing_ && wanted != 0) {
      const std::uint32_t run = std::min(wanted, memory_.bytes - position_);
      scratch_.insert(scratch_.end(), memory_.host + position_, memory_.host + position_ + run);
      wanted -= run;
      position_ += run;
      if (position_ == memory_.bytes) {
        position_ = 0;
        playing_ = looping_;
      }
    }
  }
  if (scratch_.empty()) {
    return;
  }
  if (pan != 0) {
    // A pan to the right attenuates the left channel (0) by its magnitude, and the other way round.
    scale_channel(format_, pan > 0 ? 0 : 1, scratch_, decibel_gain(-std::abs(pan)));
  }
  static_cast<void>(SDL_PutAudioStreamData(stream_, scratch_.data(), static_cast<int>(scratch_.size())));
  account(scratch_);
}

void SoundBuffer::account(std::span<const std::uint8_t> frames) {
  if (dump_) {
    dump_->append(frames);
  }
  frames_played_ += frames.size() / format_.block_align;
  if (!channel_) {
    return;
  }
  peak_ = std::max(peak_, peak_of(format_.sample, frames));
  if (frames_played_ - frames_reported_ < kReportSeconds * format_.rate) {
    return;
  }
  const double decibels = peak_ > 0.0 ? 20.0 * std::log10(peak_) : -std::numeric_limits<double>::infinity();
  lucent::debug(channel_,
                "sound buffer at {:#010x}: {:.1f} s played in {} device requests, peak {:.1f} dBFS",
                memory_.guest,
                static_cast<double>(frames_played_) / format_.rate,
                requests_,
                decibels);
  frames_reported_ = frames_played_;
  peak_ = 0.0;
}

} // namespace win32guest::dsound
