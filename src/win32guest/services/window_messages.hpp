#pragma once

#include "win32guest/memory/address_space.hpp"
#include "win32guest/user/host_keys.hpp"
#include "win32guest/user/message_queues.hpp"
#include "win32guest/user/window_classes.hpp"

#include <cstdint>

namespace win32guest::process {
class Process;
}

namespace win32guest::services {

inline constexpr std::uint32_t kWmCreate = 0x0001;
inline constexpr std::uint32_t kWmDestroy = 0x0002;
inline constexpr std::uint32_t kWmMove = 0x0003;
inline constexpr std::uint32_t kWmSize = 0x0005;
inline constexpr std::uint32_t kWmActivate = 0x0006;
inline constexpr std::uint32_t kWmSetFocus = 0x0007;
inline constexpr std::uint32_t kWmKillFocus = 0x0008;
inline constexpr std::uint32_t kWmSetText = 0x000c;
inline constexpr std::uint32_t kWmGetText = 0x000d;
inline constexpr std::uint32_t kWmGetTextLength = 0x000e;
inline constexpr std::uint32_t kWmClose = 0x0010;
inline constexpr std::uint32_t kWmEraseBackground = 0x0014;
inline constexpr std::uint32_t kWmShowWindow = 0x0018;
inline constexpr std::uint32_t kWmActivateApp = 0x001c;
inline constexpr std::uint32_t kWmMouseActivate = 0x0021;
inline constexpr std::uint32_t kWmGetMinMaxInfo = 0x0024;
inline constexpr std::uint32_t kWmNcCreate = 0x0081;
inline constexpr std::uint32_t kWmNcDestroy = 0x0082;
inline constexpr std::uint32_t kWmNcCalcSize = 0x0083;
inline constexpr std::uint32_t kWmNcActivate = 0x0086;
inline constexpr std::uint32_t kWmKeyDown = 0x0100;
inline constexpr std::uint32_t kWmKeyUp = 0x0101;
inline constexpr std::uint32_t kWmChar = 0x0102;
inline constexpr std::uint32_t kWmSysKeyDown = 0x0104;
inline constexpr std::uint32_t kWmSysKeyUp = 0x0105;
inline constexpr std::uint32_t kWmSysChar = 0x0106;
inline constexpr std::uint32_t kWmSysCommand = 0x0112;

inline constexpr std::uint32_t kSizeRestored = 0;
inline constexpr std::uint32_t kSizeMinimized = 1;
inline constexpr std::uint32_t kWaInactive = 0;
inline constexpr std::uint32_t kWaActive = 1;
inline constexpr std::uint32_t kScClose = 0xf060;

// Guest RECT and POINT structures; throw std::runtime_error when unmapped.
user::Rect load_rect(const memory::AddressSpace &memory, std::uint32_t address);
void store_rect(const memory::AddressSpace &memory, std::uint32_t address, user::Rect rect);
user::Point load_point(const memory::AddressSpace &memory, std::uint32_t address);
void store_point(const memory::AddressSpace &memory, std::uint32_t address, user::Point point);

// MAKELPARAM.
std::uint32_t make_lparam(std::int32_t low, std::int32_t high);

// A class argument at `address`: an atom (MAKEINTATOM) or a UTF-16 name. Throws std::runtime_error
// for an unmapped name.
user::ClassKey class_key(const memory::AddressSpace &memory, std::uint32_t address);

// A MSG stamped with the time and cursor position, as the queue records it.
user::Message stamped(process::Process &process, user::Message message);
// PostMessage's queueing: stamped onto `thread`'s queue, waking its wait wherever it waits.
void post_message(process::Process &process, std::uint32_t thread, const user::Message &message);

// SendMessage: the window's procedure, called in guest code on `thread`, which must own the window.
// 0 for a window that no longer exists.
std::uint32_t send_message(process::Process &process, std::uint32_t thread, const user::Message &message);

// DestroyWindow: WM_DESTROY and WM_NCDESTROY to the window, then the HWND and its host window go.
// False when `window` names no window.
bool destroy_window(process::Process &process, std::uint32_t thread, std::uint32_t window);

// The active and foreground window becomes `window` (0: none), with the deactivation and
// activation messages, and the focus leaves a deactivated window.
void activate(process::Process &process, std::uint32_t thread, std::uint32_t window);
// SetFocus: WM_KILLFOCUS to the window losing it and WM_SETFOCUS to `window` (0: none).
void set_focus(process::Process &process, std::uint32_t thread, std::uint32_t window);

// The scan code a key message's lParam names.
user::ScanCode scan_code_of(std::uint32_t lparam);

// Each host window event since the last delivery that no port's host event filter takes, as the messages Windows sends
// for it, to the windows `thread` owns; each host key change to the keyboard input; then the host mouse's changes to
// the raw mouse, its buttons also as mouse messages.
void deliver_host_events(process::Process &process, std::uint32_t thread);

} // namespace win32guest::services
