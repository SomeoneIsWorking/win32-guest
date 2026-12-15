#include "win32guest/dsound/sound_output.hpp"

#include <SDL3/SDL.h>

#include <lucent/log.h>

#include <optional>

namespace win32guest::dsound {
namespace {

constexpr const char *kDummyDriver = "dummy";

// The audio subsystem started on `driver` (SDL's own choice when null) with the default playback
// device open; empty, with the subsystem stopped again, when either fails.
std::optional<SDL_AudioDeviceID> open_device(const char *driver) {
  if (driver != nullptr) {
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, driver);
  }
  const bool started = SDL_InitSubSystem(SDL_INIT_AUDIO);
  if (driver != nullptr) {
    SDL_ResetHint(SDL_HINT_AUDIO_DRIVER);
  }
  if (!started) {
    lucent::warn("audio",
                 "start SDL audio{}{}: {}",
                 driver != nullptr ? " on " : "",
                 driver != nullptr ? driver : "",
                 SDL_GetError());
    return std::nullopt;
  }
  const SDL_AudioDeviceID device = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
  if (device == 0) {
    lucent::warn("audio", "open the {} playback device: {}", SDL_GetCurrentAudioDriver(), SDL_GetError());
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    return std::nullopt;
  }
  return device;
}

} // namespace

std::shared_ptr<SoundOutput> SoundOutput::open(bool silent) {
  std::optional<SDL_AudioDeviceID> device = open_device(silent ? kDummyDriver : nullptr);
  if (!device && !silent) {
    device = open_device(kDummyDriver);
  }
  if (!device) {
    return nullptr;
  }
  SDL_AudioSpec spec{};
  int frames = 0;
  static_cast<void>(SDL_GetAudioDeviceFormat(*device, &spec, &frames));
  const char *driver = SDL_GetCurrentAudioDriver();
  lucent::debug("audio",
                "playback device {} on {}: {} Hz, {} channels, {} frames a period",
                *device,
                driver != nullptr ? driver : "?",
                spec.freq,
                spec.channels,
                frames);
  return std::shared_ptr<SoundOutput>(new SoundOutput(*device, driver != nullptr ? driver : ""));
}

SoundOutput::~SoundOutput() {
  SDL_CloseAudioDevice(device_);
  SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

} // namespace win32guest::dsound
