#pragma once

#include "win32guest/com/guid.hpp"
#include "win32guest/imports/catalog.hpp"

#include <cstdint>

namespace win32guest::process {
class Process;
} // namespace win32guest::process

namespace win32guest::services {

// The DirectSound classes CoCreateInstance makes.
inline constexpr com::Guid kClsidDirectSound = com::guid("47D4D946-62E8-11CF-93BC-444553540000");
inline constexpr com::Guid kClsidDirectSound8 = com::guid("3901CC3F-84B5-4FA4-BA35-AA8172B8A09B");

// CoCreateInstance of either class: an uninitialised IDirectSound8 for IID_IDirectSound8,
// IID_IDirectSound or IID_IUnknown, stored in `object`. Returns the HRESULT.
std::uint32_t create_direct_sound(process::Process &process, const com::Guid &iid, std::uint32_t &object);

// DirectSound 8 over SDL3 audio: the methods of IDirectSound8 and its primary and secondary buffers.
// The module exports no DirectSoundCreate yet, so a guest that loads dsound.dll for it finds none.
void add_dsound_services(imports::Catalog &catalog);

} // namespace win32guest::services
