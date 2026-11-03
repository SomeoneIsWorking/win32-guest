#pragma once

#include <cstdint>

namespace win32guest {

// The Win32 error codes services report through SetLastError or return.

inline constexpr std::uint32_t kErrorSuccess = 0;
inline constexpr std::uint32_t kErrorFileNotFound = 2;
inline constexpr std::uint32_t kErrorPathNotFound = 3;
inline constexpr std::uint32_t kErrorTooManyOpenFiles = 4;
inline constexpr std::uint32_t kErrorAccessDenied = 5;
inline constexpr std::uint32_t kErrorInvalidHandle = 6;
inline constexpr std::uint32_t kErrorNotEnoughMemory = 8;
inline constexpr std::uint32_t kErrorNoMoreFiles = 18;
inline constexpr std::uint32_t kErrorBadLength = 24;
inline constexpr std::uint32_t kErrorGenFailure = 31;
inline constexpr std::uint32_t kErrorFileExists = 80;
inline constexpr std::uint32_t kErrorInvalidParameter = 87;
inline constexpr std::uint32_t kErrorDiskFull = 112;
inline constexpr std::uint32_t kErrorInsufficientBuffer = 122;
inline constexpr std::uint32_t kErrorModNotFound = 126;
inline constexpr std::uint32_t kErrorProcNotFound = 127;
inline constexpr std::uint32_t kErrorNegativeSeek = 131;
inline constexpr std::uint32_t kErrorDirNotEmpty = 145;
inline constexpr std::uint32_t kErrorAlreadyExists = 183;
inline constexpr std::uint32_t kErrorEnvvarNotFound = 203;
inline constexpr std::uint32_t kErrorFilenameExcedRange = 206;
inline constexpr std::uint32_t kErrorMoreData = 234;
inline constexpr std::uint32_t kErrorNoMoreItems = 259;
inline constexpr std::uint32_t kErrorNotOwner = 288;
inline constexpr std::uint32_t kErrorTooManyPosts = 298;
inline constexpr std::uint32_t kErrorInvalidAddress = 487;
inline constexpr std::uint32_t kErrorNoAccess = 998;
inline constexpr std::uint32_t kErrorNoUnicodeTranslation = 1113;
inline constexpr std::uint32_t kErrorMappedAlignment = 1132;
inline constexpr std::uint32_t kErrorResourceNameNotFound = 1814;
inline constexpr std::uint32_t kErrorWinHttpTimeout = 12002;
inline constexpr std::uint32_t kErrorWinHttpInvalidUrl = 12005;
inline constexpr std::uint32_t kErrorWinHttpUnrecognizedScheme = 12006;
inline constexpr std::uint32_t kErrorWinHttpNameNotResolved = 12007;
inline constexpr std::uint32_t kErrorWinHttpIncorrectHandleState = 12019;
inline constexpr std::uint32_t kErrorWinHttpCannotConnect = 12029;
inline constexpr std::uint32_t kErrorWinHttpConnectionError = 12030;
inline constexpr std::uint32_t kErrorWinHttpHeaderNotFound = 12150;
inline constexpr std::uint32_t kErrorWinHttpSecureFailure = 12175;

} // namespace win32guest
