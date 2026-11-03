#pragma once

#include "win32guest/abi/hresults.hpp"
#include "win32guest/abi/win32_errors.hpp"

#include <cstdint>

namespace win32guest::dinput {

// The DirectInput 8 result codes.
inline constexpr std::uint32_t kDiOk = kSOk;
inline constexpr std::uint32_t kDiNoEffect = kSFalse;
inline constexpr std::uint32_t kDiBufferOverflow = kSFalse;
inline constexpr std::uint32_t kDiErrInvalidParam = kEInvalidArg;
inline constexpr std::uint32_t kDiErrNoInterface = kENoInterface;
inline constexpr std::uint32_t kDiErrNoAggregation = kClassENoAggregation;
inline constexpr std::uint32_t kDiErrDeviceNotRegistered = kRegdbEClassNotRegistered;
inline constexpr std::uint32_t kDiErrOtherAppHasPriority = kEAccessDenied;
inline constexpr std::uint32_t kDiErrNotBuffered = 0x80040207;
inline constexpr std::uint32_t kDiErrInputLost = hresult_from_win32(kErrorReadFault);
inline constexpr std::uint32_t kDiErrAcquired = hresult_from_win32(kErrorBusy);
inline constexpr std::uint32_t kDiErrNotAcquired = hresult_from_win32(kErrorInvalidAccess);
inline constexpr std::uint32_t kDiErrOldVersion = hresult_from_win32(kErrorOldWinVersion);
inline constexpr std::uint32_t kDiErrBetaVersion = hresult_from_win32(kErrorRmodeApp);

} // namespace win32guest::dinput
