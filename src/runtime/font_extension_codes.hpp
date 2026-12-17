#pragma once

#include <cstdint>

namespace opentony::runtime::font_extensions {

constexpr std::uint32_t kFirstGlyph = 59;
constexpr std::uint32_t kGlyphCount = 64;
constexpr std::uint8_t kLeftParenthesisGlyph = 59;
constexpr std::uint8_t kRightParenthesisGlyph = 60;
constexpr std::uint8_t kLeftArrowGlyph = 61;
constexpr std::uint8_t kRightArrowGlyph = 62;
constexpr std::uint8_t kTickGlyph = 63;

constexpr std::uint8_t kLeftArrowCode = 0x80;
constexpr std::uint8_t kRightArrowCode = 0x81;
constexpr std::uint8_t kTickCode = 0x82;

}  // namespace opentony::runtime::font_extensions
