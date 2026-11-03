#pragma once

#include <cstdint>
#include <optional>
#include <unordered_map>

namespace win32guest::com {

// Each guest thread's COM initialisation: the concurrency model its first CoInitializeEx chose,
// and how many initialisations CoUninitialize has still to undo.
class Apartments {
public:
  enum class Result : std::uint8_t { First, Again, ChangedMode };

  Result initialize(std::uint32_t thread, std::uint32_t model);
  // False when the thread is not initialised.
  bool uninitialize(std::uint32_t thread);

private:
  struct Apartment {
    std::uint32_t model;
    std::uint32_t count;
  };
  std::unordered_map<std::uint32_t, Apartment> threads_;
};

} // namespace win32guest::com
