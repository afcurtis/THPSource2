// What the original THPS2 game's career saves hold, for the launcher's Progress (docs/launcher/stats.md, "The original game's saves"; never for Arcade's
// CAREER: docs/ARCADE_MODE.md, "Two careers"): the goals, medals and cash pickups of each skater on each level, and the gaps found. Read only: nothing here writes a save. The standard library only.
//
// A Saves\*.SAV: a 0x200-byte header, "SC" 0x12 1 for a career, a replay and a park alike (MmuKit::save_file; src/assets/save_asset.hpp's "action type" in it is not what
// the game writes), so the kind shows in what follows. A career has its image there, 0x1dc4 bytes of the game's memory from 0x00568a68: the magic 0x101500, twenty skater records of 0x104 bytes from +4 (in one, +0x0c: a u16 a level, bits 0..9 the goals, 0x400
// gold, 0x800 silver, 0x1000 bronze; +0x44: two u32 a level, the cash pickups taken), and from +0x17d4 (0x0056a23c) the gaps, three words a level, shared by the skaters (runtime/career.hpp).
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <vector>

namespace opentony::stats {

inline constexpr int kSavedSkaters = 20;
inline constexpr int kSavedLevels = 10;   // rows 0..9: 10..12 have no goals in the original game

// a SavedCareer has room for Arcade's CAREER file too (arcade_saves.hpp): THPS1's and THPS3's levels (14..31), the new skaters (20 on)
inline constexpr int kCareerSkaters = 64;
inline constexpr int kCareerLevels = 32;

// the career image (offsets into its 0x1dc4 bytes; the record's: runtime/career.hpp)
namespace save_image {
inline constexpr std::size_t kSize = 0x1dc4, kRecords = 4, kStride = 0x104, kMasks = 0x0c, kCash = 0x44, kGaps = 0x17d4;
inline constexpr std::size_t kCustomValid = 0x1a46;   // the first created skater's valid byte: 0 or 1 in a save the game loads (Career_ApplyLoadedSave)
}  // namespace save_image
// one the game takes: its magic, 0x101500, and that byte
inline bool career_image_usable(std::span<const std::uint8_t> image) {
    return image.size() >= save_image::kSize && image[0] == 0x00 && image[1] == 0x15 && image[2] == 0x10 && image[3] == 0x00 && image[save_image::kCustomValid] <= 1;
}

struct SavedCareer {
    std::array<std::array<std::uint16_t, kCareerLevels>, kCareerSkaters> masks{};   // by skater, then level: the game's goal word
    std::array<std::array<std::array<std::uint32_t, 2>, kSavedLevels>, kSavedSkaters> cash{};   // a *.SAV's cash pickups, a bit each (arcade_career.tsv's cash0 / cash1)
    std::array<std::array<std::uint32_t, 3>, kSavedLevels> gaps{};

    bool goal(int skater, int level, int goal) const { return goal >= 0 && goal < 10 && (mask(skater, level) >> goal & 1) != 0; }
    // the best medal: "gold", "silver", "bronze" or empty
    const char* medal(int skater, int level) const {
        const std::uint16_t m = mask(skater, level);
        return (m & 0x400) != 0 ? "gold" : (m & 0x800) != 0 ? "silver" : (m & 0x1000) != 0 ? "bronze" : "";
    }
    // the gap's bit: its place in the game's gap table among the level's own (Career::gap_ordinal)
    bool gap(int level, int bit) const {
        return level >= 0 && level < kSavedLevels && bit >= 0 && bit < 96 &&
               (gaps[static_cast<std::size_t>(level)][static_cast<std::size_t>(bit / 32)] >> (bit % 32) & 1) != 0;
    }
    void add(const SavedCareer& other) {
        for (std::size_t s = 0; s < masks.size(); ++s) {
            for (std::size_t l = 0; l < masks[s].size(); ++l) {
                masks[s][l] = static_cast<std::uint16_t>(masks[s][l] | other.masks[s][l]);
            }
        }
        for (std::size_t s = 0; s < cash.size(); ++s) {
            for (std::size_t l = 0; l < cash[s].size(); ++l) {
                cash[s][l][0] |= other.cash[s][l][0];
                cash[s][l][1] |= other.cash[s][l][1];
            }
        }
        for (std::size_t l = 0; l < gaps.size(); ++l) {
            for (std::size_t w = 0; w < gaps[l].size(); ++w) {
                gaps[l][w] |= other.gaps[l][w];
            }
        }
    }

private:
    std::uint16_t mask(int skater, int level) const {
        return skater >= 0 && skater < kCareerSkaters && level >= 0 && level < kCareerLevels ? masks[static_cast<std::size_t>(skater)][static_cast<std::size_t>(level)]
                                                                                           : std::uint16_t{0};
    }
};

// What only the cheats that finish careers or mark every gap write (Career::clear_game; the menu's actions and the pause codes alike): each cash word of levels 0 to 7 full,
// where a level has far fewer than 32 pickups; every gap word full, where no level has 96 gaps. Nothing else in the save tells its goals from earned ones, so that skater's
// goals, medals and cash, or the gaps, are left out: what was got without a cheat is in stats.tsv too. Older saves are covered, and nothing is added to a save
inline bool finished_by_cheat(const std::array<std::array<std::uint32_t, 2>, kSavedLevels>& cash) {
    return std::all_of(cash.begin(), cash.begin() + 8, [](const auto& level) { return level[0] == 0xffffffffu; });
}
inline bool gaps_by_cheat(const std::array<std::array<std::uint32_t, 3>, kSavedLevels>& gaps) {
    return std::all_of(gaps.begin(), gaps.end(), [](const auto& level) { return level[0] == 0xffffffffu && level[1] == 0xffffffffu && level[2] == 0xffffffffu; });
}

// A save file's bytes, without what a cheat wrote; nothing for a replay, a park, a damaged file or one of another program
inline std::optional<SavedCareer> parse_career_save(const std::vector<std::uint8_t>& bytes) {
    using namespace save_image;
    constexpr std::size_t kImage = 0x200;
    if (bytes.size() < kImage + kSize || bytes[0] != 'S' || bytes[1] != 'C') {
        return std::nullopt;
    }
    const auto u16 = [&bytes](std::size_t at) { return static_cast<std::uint16_t>(bytes[kImage + at] | bytes[kImage + at + 1] << 8); };
    const auto u32 = [&u16](std::size_t at) { return static_cast<std::uint32_t>(u16(at)) | static_cast<std::uint32_t>(u16(at + 2)) << 16; };
    if (!career_image_usable(std::span(bytes).subspan(kImage))) {
        return std::nullopt;
    }
    SavedCareer out;
    for (std::size_t s = 0; s < std::size_t{kSavedSkaters}; ++s) {
        for (std::size_t l = 0; l < std::size_t{kSavedLevels}; ++l) {
            out.masks[s][l] = u16(kRecords + s * kStride + kMasks + l * 2);
            out.cash[s][l] = {u32(kRecords + s * kStride + kCash + l * 8), u32(kRecords + s * kStride + kCash + l * 8 + 4)};
        }
        if (finished_by_cheat(out.cash[s])) {
            out.masks[s] = {};
            out.cash[s] = {};
        }
    }
    for (std::size_t l = 0; l < out.gaps.size(); ++l) {
        for (std::size_t w = 0; w < 3; ++w) {
            out.gaps[l][w] = u32(kGaps + (l * 3 + w) * 4);
        }
    }
    if (gaps_by_cheat(out.gaps)) {
        out.gaps = {};
    }
    return out;
}

// Every career save of the folder, together (a goal got in any of them is got); empty for no folder or no save
inline SavedCareer load_career_saves(const std::filesystem::path& folder) {
    SavedCareer out;
    std::error_code error;
    for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        const std::filesystem::path ext = it->path().extension();   // (compared as a path: a name outside the code page throws nothing)
        std::error_code skip;
        if ((ext != ".SAV" && ext != ".sav" && ext != ".Sav") || !it->is_regular_file(skip)) {
            continue;
        }
        std::ifstream in(it->path(), std::ios::binary);
        std::vector<std::uint8_t> bytes(0x200 + save_image::kSize);
        if (!in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
            continue;
        }
        if (const auto one = parse_career_save(bytes)) {
            out.add(*one);
        }
    }
    return out;
}

}  // namespace opentony::stats
