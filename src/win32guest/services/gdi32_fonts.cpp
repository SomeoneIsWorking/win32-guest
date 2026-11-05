#include "win32guest/services/gdi32_fonts.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/gdi/font_library.hpp"
#include "win32guest/gdi/objects.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"
#include "win32guest/services/guest_files.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace win32guest::services {
namespace {

using process::Process;

constexpr std::uint32_t kFaceUnits = 32; // LF_FACESIZE
constexpr std::uint32_t kLogFontFixedBytes = 28;
constexpr std::uint8_t kPitchVariable = 0x01; // TMPF_FIXED_PITCH, set for a variable font
constexpr std::uint8_t kPitchVector = 0x02;
constexpr std::uint8_t kPitchTrueType = 0x04;
constexpr std::int32_t kDigitizedAspect = 96;
constexpr std::int32_t kRegularWeight = 400;
constexpr std::size_t kGlyphSetHeaderBytes = 16;

template <typename T> void put(std::vector<std::uint8_t> &bytes, T value) {
  const auto *const raw = reinterpret_cast<const std::uint8_t *>(&value);
  bytes.insert(bytes.end(), raw, raw + sizeof(T));
}

gdi::LogFont load_log_font(const memory::AddressSpace &memory, std::uint32_t address, std::string face) {
  const std::uint32_t flags = load32(memory, address + 20);
  const std::uint32_t quality = load32(memory, address + 24);
  return {.height = static_cast<std::int32_t>(load32(memory, address)),
          .width = static_cast<std::int32_t>(load32(memory, address + 4)),
          .escapement = static_cast<std::int32_t>(load32(memory, address + 8)),
          .orientation = static_cast<std::int32_t>(load32(memory, address + 12)),
          .weight = static_cast<std::int32_t>(load32(memory, address + 16)),
          .italic = static_cast<std::uint8_t>(flags),
          .underline = static_cast<std::uint8_t>(flags >> 8),
          .strike_out = static_cast<std::uint8_t>(flags >> 16),
          .charset = static_cast<std::uint8_t>(flags >> 24),
          .out_precision = static_cast<std::uint8_t>(quality),
          .clip_precision = static_cast<std::uint8_t>(quality >> 8),
          .quality = static_cast<std::uint8_t>(quality >> 16),
          .pitch_and_family = static_cast<std::uint8_t>(quality >> 24),
          .face = std::move(face)};
}

// The face name at the end of a LOGFONT, through its terminator.
template <typename Unit> std::basic_string<Unit> load_face(const memory::AddressSpace &memory, std::uint32_t address) {
  std::array<Unit, kFaceUnits> units{};
  if (!memory.read(address + kLogFontFixedBytes,
                   {reinterpret_cast<std::uint8_t *>(units.data()), units.size() * sizeof(Unit)})) {
    throw std::runtime_error("a LOGFONT is unmapped");
  }
  std::basic_string<Unit> face(units.data(), units.size());
  face.resize(std::min(face.find(Unit{}), face.size()));
  return face;
}

// (LOGFONTW)
void create_font_indirect_w(abi::GuestCall &call, Process &process) {
  const memory::AddressSpace &memory = call.memory();
  const std::uint32_t address = call.arg(0);
  gdi::LogFont font = load_log_font(memory, address, utf8_from_wide(load_face<char16_t>(memory, address)));
  lucent::debug("gdi", "CreateFontIndirectW {} height {}", font.face, font.height);
  call.ret(process.gdi_handles().insert(std::make_shared<gdi::Font>(std::move(font))));
}

// (LOGFONTA)
void create_font_indirect_a(abi::GuestCall &call, Process &process) {
  const memory::AddressSpace &memory = call.memory();
  const std::uint32_t address = call.arg(0);
  gdi::LogFont font = load_log_font(memory, address, utf8_from_ansi(load_face<char>(memory, address)));
  lucent::debug("gdi", "CreateFontIndirectA {} height {}", font.face, font.height);
  call.ret(process.gdi_handles().insert(std::make_shared<gdi::Font>(std::move(font))));
}

// (file, flags, reserved): the faces added, private to this process either way.
void add_font_resource_ex_a(abi::GuestCall &call, Process &process) {
  const ResolvedPath path = resolve_path(call, process, 0, false);
  if (!path.host) {
    call.set_last_error(missing_error(path));
    call.ret(0);
    return;
  }
  const std::uint32_t faces = process.fonts().add_file(path.host->path);
  lucent::debug("gdi", "AddFontResourceExA {}: {} faces", path.guest, faces);
  call.ret(faces);
}

// The fields both TEXTMETRICs lead with.
void put_measures(std::vector<std::uint8_t> &bytes, const gdi::TextMetrics &metrics, const gdi::LogFont &font) {
  for (const std::int32_t value : {metrics.height,
                                   metrics.ascent,
                                   metrics.descent,
                                   metrics.internal_leading,
                                   metrics.external_leading,
                                   metrics.average_width,
                                   metrics.maximum_width,
                                   font.weight != 0 ? font.weight : kRegularWeight,
                                   0,
                                   kDigitizedAspect,
                                   kDigitizedAspect}) {
    put(bytes, value);
  }
}

void put_style(std::vector<std::uint8_t> &bytes, const gdi::TextMetrics &metrics, const gdi::LogFont &font) {
  const std::uint8_t pitch = kPitchVector | kPitchTrueType | (metrics.fixed_pitch ? 0 : kPitchVariable);
  for (const std::uint8_t value : {font.italic, font.underline, font.strike_out, pitch, font.charset}) {
    put(bytes, value);
  }
  bytes.resize((bytes.size() + 3) & ~std::size_t{3});
}

void store_bytes(abi::GuestCall &call, const std::vector<std::uint8_t> &bytes) {
  if (!call.memory().write(call.arg(1), bytes)) {
    throw std::runtime_error("a TEXTMETRIC is unmapped");
  }
  call.ret(1);
}

// (dc, TEXTMETRICW)
void get_text_metrics_w(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<gdi::Font> selected = selected_font(call, process);
  if (selected == nullptr) {
    call.ret(0);
    return;
  }
  const gdi::LogFont *const font = &selected->logical();
  const gdi::TextMetrics metrics = process.fonts().metrics(*font);
  std::vector<std::uint8_t> bytes;
  put_measures(bytes, metrics, *font);
  for (const std::uint16_t value : {metrics.first_char, metrics.last_char, std::uint16_t{0x1f}, std::uint16_t{0x20}}) {
    put(bytes, value);
  }
  put_style(bytes, metrics, *font);
  store_bytes(call, bytes);
}

// (dc, TEXTMETRICA)
void get_text_metrics_a(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<gdi::Font> selected = selected_font(call, process);
  if (selected == nullptr) {
    call.ret(0);
    return;
  }
  const gdi::LogFont *const font = &selected->logical();
  const gdi::TextMetrics metrics = process.fonts().metrics(*font);
  std::vector<std::uint8_t> bytes;
  put_measures(bytes, metrics, *font);
  const auto last = static_cast<std::uint8_t>(std::min<std::uint16_t>(metrics.last_char, 0xff));
  const auto first = static_cast<std::uint8_t>(std::min<std::uint16_t>(metrics.first_char, 0xff));
  for (const std::uint8_t value : {first, last, std::uint8_t{0x1f}, std::uint8_t{0x20}}) {
    put(bytes, value);
  }
  put_style(bytes, metrics, *font);
  store_bytes(call, bytes);
}

// Glyph `i` of a request naming a first glyph and count, or an array of 16-bit glyphs instead.
std::uint32_t requested_glyph(abi::GuestCall &call, std::uint32_t i) {
  if (call.arg(3) == 0) {
    return call.arg(1) + i;
  }
  std::array<std::uint8_t, 2> unit{};
  if (!call.memory().read(call.arg(3) + i * 2, unit)) {
    throw std::runtime_error("a glyph array is unmapped");
  }
  return unit.at(0) | (std::uint32_t{unit.at(1)} << 8);
}

// (dc, first glyph, count, glyphs or null, ABC array)
void get_char_abc_widths_i(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<gdi::Font> selected = selected_font(call, process);
  if (selected == nullptr) {
    call.ret(0);
    return;
  }
  std::vector<std::uint8_t> bytes;
  for (std::uint32_t i = 0; i < call.arg(2); ++i) {
    const gdi::GlyphSpacing spacing = process.fonts().spacing(selected->logical(), requested_glyph(call, i));
    put(bytes, spacing.before);
    put(bytes, spacing.ink);
    put(bytes, spacing.after);
  }
  if (!call.memory().write(call.arg(4), bytes)) {
    throw std::runtime_error("an ABC array is unmapped");
  }
  call.ret(1);
}

// (dc, first glyph, count, glyphs or null, width array)
void get_char_width_i(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<gdi::Font> selected = selected_font(call, process);
  if (selected == nullptr) {
    call.ret(0);
    return;
  }
  std::vector<std::uint8_t> bytes;
  for (std::uint32_t i = 0; i < call.arg(2); ++i) {
    put(bytes, process.fonts().advance(selected->logical(), requested_glyph(call, i)));
  }
  if (!call.memory().write(call.arg(4), bytes)) {
    throw std::runtime_error("a width array is unmapped");
  }
  call.ret(1);
}

// (dc, GLYPHSET or null): the structure's size either way.
void get_font_unicode_ranges(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<gdi::Font> selected = selected_font(call, process);
  if (selected == nullptr) {
    call.ret(0);
    return;
  }
  const std::vector<gdi::UnicodeRange> ranges = process.fonts().unicode_ranges(selected->logical());
  std::uint32_t glyphs = 0;
  std::vector<std::uint8_t> entries;
  for (const gdi::UnicodeRange &range : ranges) {
    glyphs += range.count;
    put(entries, range.first);
    put(entries, range.count);
  }
  const auto size = static_cast<std::uint32_t>(kGlyphSetHeaderBytes + entries.size());
  if (call.arg(1) != 0) {
    std::vector<std::uint8_t> bytes;
    for (const std::uint32_t value : {size, std::uint32_t{0}, glyphs, static_cast<std::uint32_t>(ranges.size())}) {
      put(bytes, value);
    }
    bytes.insert(bytes.end(), entries.begin(), entries.end());
    if (!call.memory().write(call.arg(1), bytes)) {
      throw std::runtime_error("a GLYPHSET is unmapped");
    }
  }
  call.ret(size);
}

// (dc): no shaping flags.
void get_font_language_info(abi::GuestCall &call, Process & /*process*/) {
  call.ret(0);
}

constexpr std::array kServices{
    imports::Service{{"gdi32.dll", "AddFontResourceExA"}, add_font_resource_ex_a, 3},
    imports::Service{{"gdi32.dll", "CreateFontIndirectW"}, create_font_indirect_w, 1},
    imports::Service{{"gdi32.dll", "CreateFontIndirectA"}, create_font_indirect_a, 1},
    imports::Service{{"gdi32.dll", "GetTextMetricsW"}, get_text_metrics_w, 2},
    imports::Service{{"gdi32.dll", "GetTextMetricsA"}, get_text_metrics_a, 2},
    imports::Service{{"gdi32.dll", "GetFontLanguageInfo"}, get_font_language_info, 1},
    imports::Service{{"gdi32.dll", "GetCharABCWidthsI"}, get_char_abc_widths_i, 5},
    imports::Service{{"gdi32.dll", "GetCharWidthI"}, get_char_width_i, 5},
    imports::Service{{"gdi32.dll", "GetFontUnicodeRanges"}, get_font_unicode_ranges, 2},
};

} // namespace

std::shared_ptr<gdi::Font> selected_font(abi::GuestCall &call, Process &process) {
  const auto dc = process.gdi_handles().get<gdi::DeviceContext>(call.arg(0));
  if (dc == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
    return nullptr;
  }
  const auto font = process.gdi_handles().get<gdi::Font>(dc->font);
  if (font == nullptr) {
    throw std::runtime_error("text on a DC with the system font is not modelled");
  }
  return font;
}

std::span<const imports::Service> gdi32_fonts() {
  return kServices;
}

} // namespace win32guest::services
