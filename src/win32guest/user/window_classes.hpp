#pragma once

#include "win32guest/text/caseless.hpp"

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <variant>

namespace win32guest::user {

// What RegisterClassEx records (WNDCLASSEX). The name is host UTF-8.
struct WindowClass {
  std::string name;
  std::uint16_t atom = 0;
  std::uint32_t style = 0;
  std::uint32_t procedure = 0;
  std::uint32_t class_extra = 0;
  std::uint32_t window_extra = 0;
  std::uint32_t instance = 0;
  std::uint32_t icon = 0;
  std::uint32_t cursor = 0;
  std::uint32_t background = 0;
  std::uint32_t small_icon = 0;
};

// A class argument: an atom (MAKEINTATOM) or a name.
using ClassKey = std::variant<std::uint16_t, std::string>;

// The process's registered window classes, by caseless name and by atom.
class WindowClasses {
public:
  // The new class's atom; empty when a class of that name exists.
  std::optional<std::uint16_t> add(WindowClass window_class);
  [[nodiscard]] std::shared_ptr<const WindowClass> find(const ClassKey &key) const;
  // False when no such class is registered.
  bool remove(const ClassKey &key);

private:
  static constexpr std::uint16_t kFirstAtom = 0xc000;

  std::uint16_t next_atom_ = kFirstAtom;
  std::map<std::string, std::shared_ptr<const WindowClass>, text::CaselessLess> classes_;
};

} // namespace win32guest::user
