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
inline constexpr std::uint32_t kErrorInvalidAccess = 12;
inline constexpr std::uint32_t kErrorNoMoreFiles = 18;
inline constexpr std::uint32_t kErrorBadLength = 24;
inline constexpr std::uint32_t kErrorReadFault = 30;
inline constexpr std::uint32_t kErrorGenFailure = 31;
inline constexpr std::uint32_t kErrorFileExists = 80;
inline constexpr std::uint32_t kErrorInvalidParameter = 87;
inline constexpr std::uint32_t kErrorDiskFull = 112;
inline constexpr std::uint32_t kErrorInsufficientBuffer = 122;
inline constexpr std::uint32_t kErrorModNotFound = 126;
inline constexpr std::uint32_t kErrorProcNotFound = 127;
inline constexpr std::uint32_t kErrorNegativeSeek = 131;
inline constexpr std::uint32_t kErrorDirNotEmpty = 145;
inline constexpr std::uint32_t kErrorBusy = 170;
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
inline constexpr std::uint32_t kErrorOldWinVersion = 1150;
inline constexpr std::uint32_t kErrorRmodeApp = 1153;
inline constexpr std::uint32_t kErrorInvalidWindowHandle = 1400;
inline constexpr std::uint32_t kErrorCannotFindWndClass = 1407;
inline constexpr std::uint32_t kErrorClassAlreadyExists = 1410;
inline constexpr std::uint32_t kErrorClassDoesNotExist = 1411;
inline constexpr std::uint32_t kErrorInvalidHookHandle = 1404;
inline constexpr std::uint32_t kErrorInvalidIndex = 1413;
inline constexpr std::uint32_t kErrorInvalidThreadId = 1444;
inline constexpr std::uint32_t kErrorResourceTypeNotFound = 1813;
inline constexpr std::uint32_t kErrorResourceNameNotFound = 1814;
inline constexpr std::uint32_t kWsaEIntr = 10004;
inline constexpr std::uint32_t kWsaEBadf = 10009;
inline constexpr std::uint32_t kWsaEAcces = 10013;
inline constexpr std::uint32_t kWsaEFault = 10014;
inline constexpr std::uint32_t kWsaEInval = 10022;
inline constexpr std::uint32_t kWsaEMfile = 10024;
inline constexpr std::uint32_t kWsaEWouldBlock = 10035;
inline constexpr std::uint32_t kWsaEInProgress = 10036;
inline constexpr std::uint32_t kWsaEAlready = 10037;
inline constexpr std::uint32_t kWsaENotSock = 10038;
inline constexpr std::uint32_t kWsaEDestAddrReq = 10039;
inline constexpr std::uint32_t kWsaEMsgSize = 10040;
inline constexpr std::uint32_t kWsaEProtoType = 10041;
inline constexpr std::uint32_t kWsaENoProtoOpt = 10042;
inline constexpr std::uint32_t kWsaEProtoNoSupport = 10043;
inline constexpr std::uint32_t kWsaESocktNoSupport = 10044;
inline constexpr std::uint32_t kWsaEOpNotSupp = 10045;
inline constexpr std::uint32_t kWsaEAfNoSupport = 10047;
inline constexpr std::uint32_t kWsaEAddrInUse = 10048;
inline constexpr std::uint32_t kWsaEAddrNotAvail = 10049;
inline constexpr std::uint32_t kWsaENetDown = 10050;
inline constexpr std::uint32_t kWsaENetUnreach = 10051;
inline constexpr std::uint32_t kWsaEConnAborted = 10053;
inline constexpr std::uint32_t kWsaEConnReset = 10054;
inline constexpr std::uint32_t kWsaENoBufs = 10055;
inline constexpr std::uint32_t kWsaEIsConn = 10056;
inline constexpr std::uint32_t kWsaENotConn = 10057;
inline constexpr std::uint32_t kWsaEShutdown = 10058;
inline constexpr std::uint32_t kWsaETimedOut = 10060;
inline constexpr std::uint32_t kWsaEConnRefused = 10061;
inline constexpr std::uint32_t kWsaEHostUnreach = 10065;
inline constexpr std::uint32_t kWsaVerNotSupported = 10092;
inline constexpr std::uint32_t kWsaNotInitialised = 10093;
inline constexpr std::uint32_t kWsaHostNotFound = 11001;
inline constexpr std::uint32_t kWsaTryAgain = 11002;
inline constexpr std::uint32_t kWsaNoRecovery = 11003;
inline constexpr std::uint32_t kWsaNoData = 11004;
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
