#pragma once

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/kernel/kernel_object.hpp"
#include "win32guest/process/process.hpp"

#include <memory>
#include <optional>
#include <string>

namespace win32guest::services {

// The object name argument `index` of a Create* or Open* call; empty for a null pointer.
std::optional<std::u16string> object_name(abi::GuestCall &call, unsigned index, bool wide_strings);

// Create*: a new object, or with a name, the live object of that name and ERROR_ALREADY_EXISTS.
template <class T, class Make>
void create_object(abi::GuestCall &call,
                   process::Process &process,
                   const std::optional<std::u16string> &name,
                   Make make) {
  std::shared_ptr<kernel::KernelObject> object;
  std::uint32_t error = kErrorSuccess;
  if (name) {
    auto opened = process.names().open_or_create(*name, [&] {
      return std::shared_ptr<kernel::KernelObject>(make());
    });
    if (std::dynamic_pointer_cast<T>(opened.object) == nullptr) {
      call.set_last_error(kErrorInvalidHandle);
      call.ret(0);
      return;
    }
    object = std::move(opened.object);
    error = opened.existed ? kErrorAlreadyExists : kErrorSuccess;
  } else {
    object = make();
  }
  call.set_last_error(error);
  call.ret(process.handles().insert(std::move(object)));
}

} // namespace win32guest::services
