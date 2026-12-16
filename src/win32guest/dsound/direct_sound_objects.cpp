#include "win32guest/dsound/direct_sound_objects.hpp"

#include <lucent/log.h>

#include <format>
#include <stdexcept>

namespace win32guest::dsound {
std::uint32_t DirectSoundObjects::add_direct_sound(memory::AddressSpace &memory,
                                                   imports::ThunkTable &thunks,
                                                   std::span<const imports::Service> slots) {
  auto object = std::make_unique<Object>();
  object->device = std::make_unique<DirectSound>();
  return add(memory, vtables_.vtable(memory, thunks, slots), std::move(object));
}

bool DirectSoundObjects::open(std::uint32_t direct_sound) {
  DirectSound &device = this->direct_sound(direct_sound);
  device.output = SoundOutput::open(settings_.silent);
  return device.output != nullptr;
}

std::uint32_t DirectSoundObjects::primary_buffer(memory::AddressSpace &memory,
                                                 imports::ThunkTable &thunks,
                                                 std::span<const imports::Service> slots,
                                                 std::uint32_t direct_sound,
                                                 std::uint32_t flags) {
  DirectSound &device = this->direct_sound(direct_sound);
  if (device.primary != 0) {
    add_reference(device.primary);
    return device.primary;
  }
  auto object = std::make_unique<Object>();
  object->owner = direct_sound;
  object->primary = std::make_unique<PrimaryBuffer>(PrimaryBuffer{direct_sound, flags, primary_start_format()});
  device.primary = add(memory, vtables_.vtable(memory, thunks, slots), std::move(object));
  return device.primary;
}

std::optional<std::uint32_t> DirectSoundObjects::add_secondary_buffer(memory::AddressSpace &memory,
                                                                      imports::ThunkTable &thunks,
                                                                      std::span<const imports::Service> slots,
                                                                      std::uint32_t direct_sound,
                                                                      SecondaryRequest request) {
  const std::uint32_t bytes = request.bytes;
  const std::uint32_t flags = request.flags;
  const DirectSound &device = this->direct_sound(direct_sound);
  const std::optional<std::uint32_t> guest = memory.commit_anywhere(bytes, memory::RegionType::Private);
  if (!guest) {
    return std::nullopt;
  }
  const X86pMem &view = memory.memory();
  const SoundBuffer::Memory bytes_of{*guest, view.host + (*guest - view.lo), bytes};
  std::optional<std::filesystem::path> dump;
  ++buffers_made_;
  if (!settings_.dump_directory.empty() && dump_channel_) {
    dump = settings_.dump_directory / std::format("dsound-buffer-{}.wav", buffers_made_);
  }
  auto object = std::make_unique<Object>();
  object->owner = direct_sound;
  object->secondary = std::make_unique<SoundBuffer>(device.output, bytes_of, flags, std::move(request.format), dump);
  const std::uint32_t address = add(memory, vtables_.vtable(memory, thunks, slots), std::move(object));
  lucent::debug("audio",
                "sound buffer {:#010x}: {} bytes at {:#010x}, {} Hz, {} channels, {} bytes a frame, flags {:#x}{}",
                address,
                bytes,
                *guest,
                secondary(address).format().rate,
                secondary(address).format().channels,
                secondary(address).format().block_align,
                flags,
                dump ? " dumped to " + dump->string() : std::string());
  return address;
}

DirectSound &DirectSoundObjects::direct_sound(std::uint32_t address) const {
  const Object &found = object(address);
  if (!found.device) {
    throw std::runtime_error(std::format("{:#010x} is no IDirectSound8", address));
  }
  return *found.device;
}

SoundBuffer &DirectSoundObjects::secondary(std::uint32_t address) const {
  const Object &found = object(address);
  if (!found.secondary) {
    throw std::runtime_error(std::format("{:#010x} is no secondary sound buffer", address));
  }
  return *found.secondary;
}

PrimaryBuffer &DirectSoundObjects::primary(std::uint32_t address) const {
  const Object &found = object(address);
  if (!found.primary) {
    throw std::runtime_error(std::format("{:#010x} is no primary sound buffer", address));
  }
  return *found.primary;
}

bool DirectSoundObjects::is_primary(std::uint32_t address) const {
  return object(address).primary != nullptr;
}

bool DirectSoundObjects::is_direct_sound(std::uint32_t address) const {
  return object(address).device != nullptr;
}

std::uint32_t DirectSoundObjects::add_reference(std::uint32_t address) {
  return ++object(address).references;
}

std::uint32_t DirectSoundObjects::release(memory::AddressSpace &memory, std::uint32_t address) {
  Object &found = object(address);
  if (--found.references != 0) {
    return found.references;
  }
  if (found.device) {
    std::vector<std::uint32_t> buffers;
    for (const auto &[buffer, held] : objects_) {
      if (held->owner == address) {
        buffers.push_back(buffer);
      }
    }
    for (const std::uint32_t buffer : buffers) {
      destroy(memory, buffer);
    }
  } else if (found.primary) {
    direct_sound(found.owner).primary = 0;
  }
  destroy(memory, address);
  return 0;
}

std::uint32_t
DirectSoundObjects::add(memory::AddressSpace &memory, std::uint32_t vtable, std::unique_ptr<Object> object) {
  const std::uint32_t address = proxies_.proxy(memory, object.get(), vtable);
  objects_.emplace(address, std::move(object));
  return address;
}

DirectSoundObjects::Object &DirectSoundObjects::object(std::uint32_t address) const {
  const auto found = objects_.find(address);
  if (found == objects_.end()) {
    throw std::runtime_error(std::format("{:#010x} is no DirectSound object", address));
  }
  return *found->second;
}

void DirectSoundObjects::destroy(memory::AddressSpace &memory, std::uint32_t address) {
  const auto found = objects_.find(address);
  std::optional<std::uint32_t> guest;
  if (found->second->secondary) {
    guest = found->second->secondary->memory().guest;
  }
  objects_.erase(found); // a secondary buffer's stream ends here, before its memory goes
  proxies_.forget(address);
  if (guest && !memory.release(*guest)) {
    lucent::warn("audio", "cannot release sound buffer memory at {:#010x}", *guest);
  }
}

} // namespace win32guest::dsound
