#pragma once

#include <cstdint>
#include <optional>

namespace win32guest::user {

// A set-1 scan code and whether it carries the E0 prefix.
struct ScanCode {
  std::uint8_t code;
  bool extended;
};

// One physical key as Windows names it: its virtual key (the left or right one for a modifier) and
// its scan code.
struct WindowsKey {
  std::uint8_t virtual_key;
  ScanCode scan;
};

// One host key going down, repeating or coming up.
struct KeyChange {
  WindowsKey key;
  bool pressed;
  bool repeat;
};

// The Windows key of an SDL scancode; empty for a key Windows keyboards lack.
std::optional<WindowsKey> windows_key(std::uint32_t sdl_scancode);

// The modifier states a key's character depends on.
struct CharacterModifiers {
  bool shift;
  bool caps_lock;
  bool control;
  bool alt_graph;
};

// The UTF-16 character the host keyboard layout gives the key with `scan`, as
// TranslateMessage would; empty for a key that types none.
std::optional<char16_t> key_character(ScanCode scan, CharacterModifiers modifiers);

} // namespace win32guest::user
