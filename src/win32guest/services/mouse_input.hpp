#pragma once

#include "win32guest/user/message_queues.hpp"
#include "win32guest/user/raw_mouse.hpp"

namespace win32guest::process {
class Process;
} // namespace win32guest::process

namespace win32guest::services {

// Host mouse motion to the guest: the cursor moves by it inside its clip rectangle, a mickey to a
// pixel, and WM_MOUSEMOVE is posted to the window with the mouse capture, else to the one moved over.
void route_mouse_motion(process::Process &process, const user::MouseChange &change);

// A host mouse button change to the guest: the button's key state, then its button message at the
// guest's cursor, posted to the window with the mouse capture, else to the window clicked. A press
// that doubles the last one is a double-click message when the window's class asks for them.
void route_mouse_button(process::Process &process, const user::MouseChange &change);

// The key state as of `message` when it is a mouse button's, which the guest has just taken.
void synchronize_mouse_button(process::Process &process, const user::Message &message);

} // namespace win32guest::services
