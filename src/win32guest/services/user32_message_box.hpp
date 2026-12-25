#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// MessageBoxW: the message goes to the log and into a box of the host's, which waits for the player's answer.
std::span<const imports::Service> user32_message_box();

} // namespace win32guest::services
