#pragma once

#include <cstdint>

namespace win32guest {

// The COM result codes services return.
inline constexpr std::uint32_t kSOk = 0;
inline constexpr std::uint32_t kSFalse = 1;
inline constexpr std::uint32_t kENotImplemented = 0x80004001;
inline constexpr std::uint32_t kENoInterface = 0x80004002;
inline constexpr std::uint32_t kEPointer = 0x80004003;
inline constexpr std::uint32_t kClassENoAggregation = 0x80040110;
inline constexpr std::uint32_t kRegdbEClassNotRegistered = 0x80040154;
inline constexpr std::uint32_t kRpcEChangedMode = 0x80010106;
inline constexpr std::uint32_t kEAccessDenied = 0x80070005;
inline constexpr std::uint32_t kEHandle = 0x80070006;
inline constexpr std::uint32_t kEOutOfMemory = 0x8007000e;
inline constexpr std::uint32_t kEInvalidArg = 0x80070057;

// HRESULT_FROM_WIN32
constexpr std::uint32_t hresult_from_win32(std::uint32_t error) {
  return error == 0 ? kSOk : (error & 0xffffU) | 0x80070000U;
}

} // namespace win32guest
