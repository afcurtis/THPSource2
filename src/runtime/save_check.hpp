#pragma once
// retail_fixes: is a career save read from the disk fit to become the career? Retail looks at the format word and one byte of the first created skater and takes the rest as it is
// (re/evidence/functions/career-save-runtime.md: no checksum), so a save cut short or damaged has the menus index past their tables. Only what no good save can hold is refused;
// scores, cash and goals are the player's and never judged. A refused file is answered as one that could not be read: the message, and the career in play stays.
#include <cstddef>
#include <cstdint>
#include <span>

namespace opentony::runtime::save_check {

inline constexpr std::size_t kImageBytes = 0x1dc4;
inline constexpr std::uint8_t kUnread = 0xcd;   // the load buffer's bytes before the read: the image's last word still so is a file cut short

[[nodiscard]] inline bool career_usable(std::span<const std::uint8_t> image) {
    if (image.size() < kImageBytes) {
        return false;
    }
    const auto word = [&](std::size_t at) { return static_cast<std::uint32_t>(image[at] | image[at + 1] << 8 | image[at + 2] << 16) | static_cast<std::uint32_t>(image[at + 3]) << 24; };
    const auto ends = [&](std::size_t at, std::size_t room) {
        for (std::size_t k = 0; k < room; ++k) {
            if (image[at + k] == 0) {
                return true;
            }
        }
        return false;
    };
    if (word(kImageBytes - 4) == 0xcdcdcdcdu || word(0) != 0x101500u) {
        return false;
    }
    for (std::size_t record = 0; record < 20; ++record) {
        for (std::size_t slot = 0; slot < 5; ++slot) {   // the specials' key combinations: one of 36 or none
            const std::uint8_t combo = image[4 + record * 0x104 + 0xcc + 0x30 + slot];
            if (combo >= 36 && combo != 0xff) {
                return false;
            }
        }
    }
    for (std::size_t player = 0; player < 2; ++player) {
        // the skater, his clothes, and the deck he rides in its set (the character whose decks they are): a pro's set has 8 decks, a created skater's (13..16) has 20 (issue #27)
        const std::uint8_t set = image[0x1c20 + player];
        const std::uint8_t decks = set >= 13 && set <= 16 ? 20 : 8;
        if (image[0x1870 + player] > 20 || image[0x1872 + player] > 7 || set > 20 || image[0x1874 + player] >= decks) {
            return false;
        }
    }
    if (word(0x1a0c) > 0xb || !ends(0x1a10, 0xb + 5) || !ends(0x19a0, 0x64)) {   // the last word typed (SKATE's horse word), the initials
        return false;
    }
    for (std::size_t slot = 0; slot < 4; ++slot) {   // the created skaters (create_records.hpp)
        const std::size_t at = 0x1a20 + slot * 0x80;
        if (!ends(at, 16) || !ends(at + 0x10, 16) || image[at + 0x24] > 2 || image[at + 0x25] > 1 || image[at + 0x26] > 1) {
            return false;
        }
        for (std::size_t kind = 0; kind < 7; ++kind) {
            if (const std::uint32_t set = word(at + 0x64 + 4 * kind); set != 0xffffffffu && set >= 0x180) {
                return false;
            }
        }
    }
    return true;
}

// A saved replay: the 0x200-byte card header, then a stream or two. Retail plays what is there. Its first 0x40 bytes must name what the game has; a replay saved by this program also has
// a sum of the streams in the card header's reserved bytes, so any damage to it shows. (The game's own replays have none and are judged by the header alone.)
inline constexpr std::uint32_t kReplaySumAt = 0x44, kReplaySumMark = 0x31525454;   // the mark, the streams' bytes, the sum
inline constexpr std::uint32_t kReplayStreamBytes = 0x7fe00;

[[nodiscard]] inline bool replay_usable(std::span<const std::uint8_t> stream) {
    if (stream.size() < 0x40) {
        return false;
    }
    const auto half = [&](std::size_t at) { return static_cast<std::uint32_t>(stream[at] | stream[at + 1] << 8); };
    const std::uint32_t frames = half(0) | half(2) << 16, players = half(0x2c);
    if (frames == 0 || frames > 0x100000 || players < 1 || players > 2 || half(0x32) > 12 || half(0x34) > 0x20) {   // the level, the mode
        return false;
    }
    for (std::size_t player = 0; player < players; ++player) {
        if (stream[0x2e + player] > 20 || stream[0x30 + player] > 7) {   // the skater, his clothes
            return false;
        }
    }
    return true;
}

[[nodiscard]] inline std::uint32_t replay_sum(std::uint32_t sum, std::span<const std::uint8_t> bytes) {
    for (const std::uint8_t byte : bytes) {
        sum = (sum ^ byte) * 0x01000193u;
    }
    return sum;
}

}  // namespace opentony::runtime::save_check
