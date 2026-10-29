#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace win32guest::text {

inline constexpr std::uint32_t kAnsiCodePage = 1252;
inline constexpr std::uint32_t kOemCodePage = 437;
inline constexpr std::uint32_t kUtf8CodePage = 65001;

// Whether the conversions below handle `code_page`. CP_ACP (0) and CP_OEMCP (1) name the defaults.
[[nodiscard]] bool supported(std::uint32_t code_page);

// Empty optional for an unsupported code page or, from UTF-8, an invalid sequence.
[[nodiscard]] std::optional<std::u16string> to_utf16(std::string_view bytes, std::uint32_t code_page);
// Characters the code page cannot hold become '?', as WideCharToMultiByte's default character.
[[nodiscard]] std::optional<std::string> from_utf16(std::u16string_view units, std::uint32_t code_page);

} // namespace win32guest::text
