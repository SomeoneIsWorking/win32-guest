#include "win32guest/user/host_keys.hpp"

#include <SDL3/SDL.h>

#include <array>

namespace win32guest::user {
namespace {

struct KeyRow {
  SDL_Scancode scancode;
  WindowsKey key;
};

constexpr std::uint8_t kVkBack = 0x08;
constexpr std::uint8_t kVkReturn = 0x0d;
constexpr std::uint8_t kVkEscape = 0x1b;

// The keys of a Windows 104/105-key keyboard. Numpad keys are the NumLock-on ones.
constexpr std::array kKeys{
    KeyRow{SDL_SCANCODE_A, {'A', {0x1e, false}}},
    KeyRow{SDL_SCANCODE_B, {'B', {0x30, false}}},
    KeyRow{SDL_SCANCODE_C, {'C', {0x2e, false}}},
    KeyRow{SDL_SCANCODE_D, {'D', {0x20, false}}},
    KeyRow{SDL_SCANCODE_E, {'E', {0x12, false}}},
    KeyRow{SDL_SCANCODE_F, {'F', {0x21, false}}},
    KeyRow{SDL_SCANCODE_G, {'G', {0x22, false}}},
    KeyRow{SDL_SCANCODE_H, {'H', {0x23, false}}},
    KeyRow{SDL_SCANCODE_I, {'I', {0x17, false}}},
    KeyRow{SDL_SCANCODE_J, {'J', {0x24, false}}},
    KeyRow{SDL_SCANCODE_K, {'K', {0x25, false}}},
    KeyRow{SDL_SCANCODE_L, {'L', {0x26, false}}},
    KeyRow{SDL_SCANCODE_M, {'M', {0x32, false}}},
    KeyRow{SDL_SCANCODE_N, {'N', {0x31, false}}},
    KeyRow{SDL_SCANCODE_O, {'O', {0x18, false}}},
    KeyRow{SDL_SCANCODE_P, {'P', {0x19, false}}},
    KeyRow{SDL_SCANCODE_Q, {'Q', {0x10, false}}},
    KeyRow{SDL_SCANCODE_R, {'R', {0x13, false}}},
    KeyRow{SDL_SCANCODE_S, {'S', {0x1f, false}}},
    KeyRow{SDL_SCANCODE_T, {'T', {0x14, false}}},
    KeyRow{SDL_SCANCODE_U, {'U', {0x16, false}}},
    KeyRow{SDL_SCANCODE_V, {'V', {0x2f, false}}},
    KeyRow{SDL_SCANCODE_W, {'W', {0x11, false}}},
    KeyRow{SDL_SCANCODE_X, {'X', {0x2d, false}}},
    KeyRow{SDL_SCANCODE_Y, {'Y', {0x15, false}}},
    KeyRow{SDL_SCANCODE_Z, {'Z', {0x2c, false}}},
    KeyRow{SDL_SCANCODE_1, {'1', {0x02, false}}},
    KeyRow{SDL_SCANCODE_2, {'2', {0x03, false}}},
    KeyRow{SDL_SCANCODE_3, {'3', {0x04, false}}},
    KeyRow{SDL_SCANCODE_4, {'4', {0x05, false}}},
    KeyRow{SDL_SCANCODE_5, {'5', {0x06, false}}},
    KeyRow{SDL_SCANCODE_6, {'6', {0x07, false}}},
    KeyRow{SDL_SCANCODE_7, {'7', {0x08, false}}},
    KeyRow{SDL_SCANCODE_8, {'8', {0x09, false}}},
    KeyRow{SDL_SCANCODE_9, {'9', {0x0a, false}}},
    KeyRow{SDL_SCANCODE_0, {'0', {0x0b, false}}},
    KeyRow{SDL_SCANCODE_RETURN, {kVkReturn, {0x1c, false}}},
    KeyRow{SDL_SCANCODE_ESCAPE, {kVkEscape, {0x01, false}}},
    KeyRow{SDL_SCANCODE_BACKSPACE, {kVkBack, {0x0e, false}}},
    KeyRow{SDL_SCANCODE_TAB, {0x09, {0x0f, false}}},
    KeyRow{SDL_SCANCODE_SPACE, {0x20, {0x39, false}}},
    KeyRow{SDL_SCANCODE_MINUS, {0xbd, {0x0c, false}}},
    KeyRow{SDL_SCANCODE_EQUALS, {0xbb, {0x0d, false}}},
    KeyRow{SDL_SCANCODE_LEFTBRACKET, {0xdb, {0x1a, false}}},
    KeyRow{SDL_SCANCODE_RIGHTBRACKET, {0xdd, {0x1b, false}}},
    KeyRow{SDL_SCANCODE_BACKSLASH, {0xdc, {0x2b, false}}},
    KeyRow{SDL_SCANCODE_SEMICOLON, {0xba, {0x27, false}}},
    KeyRow{SDL_SCANCODE_APOSTROPHE, {0xde, {0x28, false}}},
    KeyRow{SDL_SCANCODE_GRAVE, {0xc0, {0x29, false}}},
    KeyRow{SDL_SCANCODE_COMMA, {0xbc, {0x33, false}}},
    KeyRow{SDL_SCANCODE_PERIOD, {0xbe, {0x34, false}}},
    KeyRow{SDL_SCANCODE_SLASH, {0xbf, {0x35, false}}},
    KeyRow{SDL_SCANCODE_NONUSBACKSLASH, {0xe2, {0x56, false}}},
    KeyRow{SDL_SCANCODE_CAPSLOCK, {0x14, {0x3a, false}}},
    KeyRow{SDL_SCANCODE_F1, {0x70, {0x3b, false}}},
    KeyRow{SDL_SCANCODE_F2, {0x71, {0x3c, false}}},
    KeyRow{SDL_SCANCODE_F3, {0x72, {0x3d, false}}},
    KeyRow{SDL_SCANCODE_F4, {0x73, {0x3e, false}}},
    KeyRow{SDL_SCANCODE_F5, {0x74, {0x3f, false}}},
    KeyRow{SDL_SCANCODE_F6, {0x75, {0x40, false}}},
    KeyRow{SDL_SCANCODE_F7, {0x76, {0x41, false}}},
    KeyRow{SDL_SCANCODE_F8, {0x77, {0x42, false}}},
    KeyRow{SDL_SCANCODE_F9, {0x78, {0x43, false}}},
    KeyRow{SDL_SCANCODE_F10, {0x79, {0x44, false}}},
    KeyRow{SDL_SCANCODE_F11, {0x7a, {0x57, false}}},
    KeyRow{SDL_SCANCODE_F12, {0x7b, {0x58, false}}},
    KeyRow{SDL_SCANCODE_PRINTSCREEN, {0x2c, {0x37, true}}},
    KeyRow{SDL_SCANCODE_SCROLLLOCK, {0x91, {0x46, false}}},
    KeyRow{SDL_SCANCODE_PAUSE, {0x13, {0x45, false}}},
    KeyRow{SDL_SCANCODE_INSERT, {0x2d, {0x52, true}}},
    KeyRow{SDL_SCANCODE_HOME, {0x24, {0x47, true}}},
    KeyRow{SDL_SCANCODE_PAGEUP, {0x21, {0x49, true}}},
    KeyRow{SDL_SCANCODE_DELETE, {0x2e, {0x53, true}}},
    KeyRow{SDL_SCANCODE_END, {0x23, {0x4f, true}}},
    KeyRow{SDL_SCANCODE_PAGEDOWN, {0x22, {0x51, true}}},
    KeyRow{SDL_SCANCODE_RIGHT, {0x27, {0x4d, true}}},
    KeyRow{SDL_SCANCODE_LEFT, {0x25, {0x4b, true}}},
    KeyRow{SDL_SCANCODE_DOWN, {0x28, {0x50, true}}},
    KeyRow{SDL_SCANCODE_UP, {0x26, {0x48, true}}},
    KeyRow{SDL_SCANCODE_NUMLOCKCLEAR, {0x90, {0x45, true}}},
    KeyRow{SDL_SCANCODE_KP_DIVIDE, {0x6f, {0x35, true}}},
    KeyRow{SDL_SCANCODE_KP_MULTIPLY, {0x6a, {0x37, false}}},
    KeyRow{SDL_SCANCODE_KP_MINUS, {0x6d, {0x4a, false}}},
    KeyRow{SDL_SCANCODE_KP_PLUS, {0x6b, {0x4e, false}}},
    KeyRow{SDL_SCANCODE_KP_ENTER, {kVkReturn, {0x1c, true}}},
    KeyRow{SDL_SCANCODE_KP_1, {0x61, {0x4f, false}}},
    KeyRow{SDL_SCANCODE_KP_2, {0x62, {0x50, false}}},
    KeyRow{SDL_SCANCODE_KP_3, {0x63, {0x51, false}}},
    KeyRow{SDL_SCANCODE_KP_4, {0x64, {0x4b, false}}},
    KeyRow{SDL_SCANCODE_KP_5, {0x65, {0x4c, false}}},
    KeyRow{SDL_SCANCODE_KP_6, {0x66, {0x4d, false}}},
    KeyRow{SDL_SCANCODE_KP_7, {0x67, {0x47, false}}},
    KeyRow{SDL_SCANCODE_KP_8, {0x68, {0x48, false}}},
    KeyRow{SDL_SCANCODE_KP_9, {0x69, {0x49, false}}},
    KeyRow{SDL_SCANCODE_KP_0, {0x60, {0x52, false}}},
    KeyRow{SDL_SCANCODE_KP_PERIOD, {0x6e, {0x53, false}}},
    KeyRow{SDL_SCANCODE_APPLICATION, {0x5d, {0x5d, true}}},
    KeyRow{SDL_SCANCODE_LCTRL, {0xa2, {0x1d, false}}},
    KeyRow{SDL_SCANCODE_LSHIFT, {0xa0, {0x2a, false}}},
    KeyRow{SDL_SCANCODE_LALT, {0xa4, {0x38, false}}},
    KeyRow{SDL_SCANCODE_LGUI, {0x5b, {0x5b, true}}},
    KeyRow{SDL_SCANCODE_RCTRL, {0xa3, {0x1d, true}}},
    KeyRow{SDL_SCANCODE_RSHIFT, {0xa1, {0x36, false}}},
    KeyRow{SDL_SCANCODE_RALT, {0xa5, {0x38, true}}},
    KeyRow{SDL_SCANCODE_RGUI, {0x5c, {0x5c, true}}},
};

} // namespace

std::optional<WindowsKey> windows_key(std::uint32_t sdl_scancode) {
  for (const KeyRow &row : kKeys) {
    if (static_cast<std::uint32_t>(row.scancode) == sdl_scancode) {
      return row.key;
    }
  }
  return std::nullopt;
}

std::optional<char16_t> key_character(ScanCode scan, CharacterModifiers modifiers) {
  for (const KeyRow &row : kKeys) {
    if (row.key.scan.code != scan.code || row.key.scan.extended != scan.extended) {
      continue;
    }
    switch (row.key.virtual_key) {
    case kVkReturn:
      return u'\r';
    case kVkEscape:
      return u'\x1b';
    case kVkBack:
      return u'\b';
    default:
      break;
    }
    SDL_Keymod held = SDL_KMOD_NONE;
    if (modifiers.shift) {
      held |= SDL_KMOD_SHIFT;
    }
    if (modifiers.caps_lock) {
      held |= SDL_KMOD_CAPS;
    }
    if (modifiers.alt_graph) {
      held |= SDL_KMOD_MODE;
    }
    const SDL_Keycode key = SDL_GetKeyFromScancode(row.scancode, held, false);
    if ((key & SDLK_SCANCODE_MASK) != 0 || key == SDLK_UNKNOWN || key > 0xffff) {
      return std::nullopt;
    }
    if (modifiers.control && !modifiers.alt_graph) {
      const char32_t lower = key | 0x20U;
      if (lower >= U'a' && lower <= U'z') {
        return static_cast<char16_t>(lower - U'a' + 1);
      }
      return std::nullopt;
    }
    return static_cast<char16_t>(key);
  }
  return std::nullopt;
}

} // namespace win32guest::user
