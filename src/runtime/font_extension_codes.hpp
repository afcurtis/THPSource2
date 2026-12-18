#pragma once

#include <cstdint>
#include <unordered_set>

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

// The font objects ResourceKit::font_parse extended (Extended font characters on, a 59-glyph font). Only these map ( ) and the codes above to
// glyphs 59..63: a font with 64 or more glyphs of its own (S2PARK1 64, S2BIO and S2GOAL 94) keeps retail's mapping.
inline std::unordered_set<std::uint32_t>& extended_fonts() {
    static std::unordered_set<std::uint32_t> fonts;
    return fonts;
}

}  // namespace opentony::runtime::font_extensions
