#pragma once

#include "win32guest/abi/hresults.hpp"

#include <cstdint>

namespace win32guest::dsound {

// The DirectSound result codes.
inline constexpr std::uint32_t kDsOk = kSOk;
inline constexpr std::uint32_t kDsErrInvalidParam = kEInvalidArg;
inline constexpr std::uint32_t kDsErrNoInterface = kENoInterface;
inline constexpr std::uint32_t kDsErrNoAggregation = kClassENoAggregation;
inline constexpr std::uint32_t kDsErrOutOfMemory = kEOutOfMemory;
inline constexpr std::uint32_t kDsErrControlUnavailable = 0x8878001e;
inline constexpr std::uint32_t kDsErrInvalidCall = 0x88780032;
inline constexpr std::uint32_t kDsErrPriorityLevelNeeded = 0x88780046;
inline constexpr std::uint32_t kDsErrBadFormat = 0x88780064;
inline constexpr std::uint32_t kDsErrNoDriver = 0x88780078;
inline constexpr std::uint32_t kDsErrAlreadyInitialized = 0x88780082;
inline constexpr std::uint32_t kDsErrUninitialized = 0x887800aa;

} // namespace win32guest::dsound
