#include "win32guest/services/kernel32_processors.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/kernel/processors.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace win32guest::services {
namespace {

enum class Relationship : std::uint16_t { // LOGICAL_PROCESSOR_RELATIONSHIP
  ProcessorCore = 0,
  NumaNode = 1,
  Cache = 2,
  ProcessorPackage = 3,
  Group = 4,
  All = 0xffff,
};

constexpr std::size_t kInfoBytes = 24;        // SYSTEM_LOGICAL_PROCESSOR_INFORMATION
constexpr std::size_t kInfoExHeaderBytes = 8; // Relationship, Size
constexpr std::size_t kProcessorBytes = 36;   // PROCESSOR_RELATIONSHIP, one group
constexpr std::size_t kProcessorMaskOffset = 24;
constexpr std::size_t kProcessorCountOffset = 22;
constexpr std::size_t kNodeBytes = 36; // NUMA_NODE_RELATIONSHIP
constexpr std::size_t kNodeMaskOffset = 24;
constexpr std::size_t kGroupBytes = 68; // GROUP_RELATIONSHIP, one group
constexpr std::size_t kGroupInfoOffset = 24;
constexpr std::size_t kGroupInfoMaskOffset = 40;

using Bytes = std::vector<std::uint8_t>;

template <typename T> void place(Bytes &bytes, std::size_t offset, T value) {
  std::memcpy(bytes.data() + offset, &value, sizeof(T));
}

// One record of the Ex form, its body zeroed.
std::size_t open_record(Bytes &bytes, Relationship relationship, std::size_t body_bytes) {
  const std::size_t start = bytes.size();
  bytes.resize(start + kInfoExHeaderBytes + body_bytes);
  place(bytes, start, static_cast<std::uint32_t>(relationship));
  place(bytes, start + 4, static_cast<std::uint32_t>(kInfoExHeaderBytes + body_bytes));
  return start + kInfoExHeaderBytes;
}

void put_processor_record(Bytes &bytes, Relationship relationship, std::uint32_t mask) {
  const std::size_t body = open_record(bytes, relationship, kProcessorBytes);
  place(bytes, body + kProcessorCountOffset, std::uint16_t{1});
  place(bytes, body + kProcessorMaskOffset, mask);
}

Bytes records_ex(Relationship relationship) {
  const auto [count, mask] = kernel::guest_processors();
  const auto wanted = [relationship](Relationship kind) {
    return relationship == Relationship::All || relationship == kind;
  };
  Bytes bytes;
  if (wanted(Relationship::ProcessorCore)) {
    for (std::uint32_t index = 0; index < count; ++index) {
      put_processor_record(bytes, Relationship::ProcessorCore, 1U << index);
    }
  }
  if (wanted(Relationship::NumaNode)) {
    const std::size_t body = open_record(bytes, Relationship::NumaNode, kNodeBytes);
    place(bytes, body + kNodeMaskOffset, mask);
  }
  if (wanted(Relationship::ProcessorPackage)) {
    put_processor_record(bytes, Relationship::ProcessorPackage, mask);
  }
  if (wanted(Relationship::Group)) {
    const std::size_t body = open_record(bytes, Relationship::Group, kGroupBytes);
    place(bytes, body, std::uint16_t{1});
    place(bytes, body + 2, std::uint16_t{1});
    const std::size_t group = body + kGroupInfoOffset;
    place(bytes, group, static_cast<std::uint8_t>(count));
    place(bytes, group + 1, static_cast<std::uint8_t>(count));
    place(bytes, group + kGroupInfoMaskOffset, mask);
  }
  return bytes;
}

void put_record(Bytes &bytes, std::uint32_t mask, Relationship relationship) {
  const std::size_t start = bytes.size();
  bytes.resize(start + kInfoBytes);
  place(bytes, start, mask);
  place(bytes, start + 4, static_cast<std::uint32_t>(relationship));
}

Bytes records() {
  const auto [count, mask] = kernel::guest_processors();
  Bytes bytes;
  for (std::uint32_t index = 0; index < count; ++index) {
    put_record(bytes, 1U << index, Relationship::ProcessorCore);
  }
  put_record(bytes, mask, Relationship::NumaNode);
  put_record(bytes, mask, Relationship::ProcessorPackage);
  return bytes;
}

// A caller's buffer and the cell holding its size in, and the size it needs out.
struct SizedBuffer {
  std::uint32_t address;
  std::uint32_t length_cell;
};

// Stores `bytes` in the buffer, or asks for a bigger one.
void answer(abi::GuestCall &call, const Bytes &bytes, SizedBuffer buffer) {
  const memory::AddressSpace &memory = call.memory();
  const std::uint32_t capacity = load32(memory, buffer.length_cell);
  const auto needed = static_cast<std::uint32_t>(bytes.size());
  store32(memory, buffer.length_cell, needed);
  if (capacity < needed) {
    call.set_last_error(kErrorInsufficientBuffer);
    call.ret(0);
    return;
  }
  if (!memory.write(buffer.address, bytes)) {
    throw std::runtime_error("a processor information buffer is unmapped");
  }
  call.ret(1);
}

// (buffer, length)
void get_logical_processor_information(abi::GuestCall &call, process::Process & /*process*/) {
  answer(call, records(), {.address = call.arg(0), .length_cell = call.arg(1)});
}

// (relationship, buffer, length): caches are not reported.
void get_logical_processor_information_ex(abi::GuestCall &call, process::Process & /*process*/) {
  const auto relationship = static_cast<Relationship>(call.arg(0));
  if (relationship == Relationship::Cache) {
    throw std::runtime_error("GetLogicalProcessorInformationEx RelationCache is not implemented");
  }
  answer(call, records_ex(relationship), {.address = call.arg(1), .length_cell = call.arg(2)});
}

// One guest thread runs at a time; each reports processor 0 of group 0.
void get_current_processor_number(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(0);
}

// (PROCESSOR_NUMBER): Group, Number, Reserved.
void get_current_processor_number_ex(abi::GuestCall &call, process::Process & /*process*/) {
  store32(call.memory(), call.arg(0), 0);
  call.ret(0);
}

// (process, process mask, system mask)
void get_process_affinity_mask(abi::GuestCall &call, process::Process &process) {
  if (!process.handles().names_current_process(call.arg(0))) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  const std::uint32_t mask = kernel::guest_processors().mask;
  store32(call.memory(), call.arg(1), mask);
  store32(call.memory(), call.arg(2), mask);
  call.ret(1);
}

// (highest node)
void get_numa_highest_node_number(abi::GuestCall &call, process::Process & /*process*/) {
  store32(call.memory(), call.arg(0), 0);
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "GetLogicalProcessorInformation"}, get_logical_processor_information, 2},
    imports::Service{{"kernel32.dll", "GetLogicalProcessorInformationEx"}, get_logical_processor_information_ex, 3},
    imports::Service{{"kernel32.dll", "GetNumaHighestNodeNumber"}, get_numa_highest_node_number, 1},
    imports::Service{{"kernel32.dll", "GetProcessAffinityMask"}, get_process_affinity_mask, 3},
    imports::Service{{"kernel32.dll", "GetCurrentProcessorNumber"}, get_current_processor_number, 0},
    imports::Service{{"kernel32.dll", "GetCurrentProcessorNumberEx"}, get_current_processor_number_ex, 1},
};

} // namespace

std::span<const imports::Service> kernel32_processors() {
  return kServices;
}

} // namespace win32guest::services
