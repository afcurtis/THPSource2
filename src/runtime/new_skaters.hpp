// The skaters THPS2 does not have, from the THPS3 and THPS4 discs (plans PSXAssets.md A5; docs/PSX_ASSETS.md "New skaters"): their numbers, keys and what an import has of
// them. Header only, the standard library only: the launcher, the score and stats files and the game share it.
//
// The game's skater table is full (20 rows, fixed in the exe's data), so a new skater is a number from 20 on outside the game and an identity laid over a spare row in it
// (hooks/kits/standalone_new_skaters.cpp). The numbers are in the player's files (scores, stats, careers): a skater keeps his for good, a new one goes at the end.
// Settings name one by key. Without his disc he is not `there`: no list shows him, and what names him falls back to a skater the game has.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace opentony::runtime::new_skaters {

inline constexpr int kFirst = 20;   // the first number after THPS2's rows

struct Skater {
    const char* key;     // in the settings: the first game that has him, and who
    const char* name;    // shown while no import gives the disc's own
    const char* suffix;  // after the name where THPS2 has a skater of the same one
    int like;            // THPS2's row he is made of: the base stats (Original stats), the voice, his tricks when nothing gives him his own
    std::uint32_t flags; // the row's (+0x15c) beside the hidden characters' lock bits, which he has not: 0x100 no blood, no fattening (as the disc's row and Spider-Man)
};
inline constexpr std::array<Skater, 5> kSkaters{{
    {"thps3:bam", "Bam Margera", "", 12, 0},
    {"thps3:wolverine", "Wolverine", "", 19, 0x100},
    {"thps3:officer", "Officer Dick", " THPS3", 17, 0},
    {"thps4:clown", "Clown", "", 12, 0},
    {"thps4:chef", "Chef", "", 12, 0},
}};
inline constexpr int kCount = static_cast<int>(kSkaters.size());
inline constexpr int kSlots = kFirst + kCount;   // a table by skater number, THPS2's rows first

[[nodiscard]] inline constexpr bool is_new(int skater) { return skater >= kFirst && skater < kSlots; }
[[nodiscard]] inline constexpr const Skater& of(int skater) { return kSkaters[static_cast<std::size_t>(skater - kFirst)]; }
// The number of a key, -1 for none
[[nodiscard]] inline int number(std::string_view key) {
    for (int k = 0; k < kCount; ++k) {
        if (key == kSkaters[static_cast<std::size_t>(k)].key) {
            return kFirst + k;
        }
    }
    return -1;
}

// What the imports have of one (new_skaters_import.hpp find). Texts are kept for the program's life, so a pointer to one stays good after another import
struct Found {
    bool there = false;
    const char* name = nullptr;         // as shown: the disc's, with the suffix
    const char* disc_name = nullptr;    // the disc's own, as its tables of decks have it
    const char* short_name = "";
    std::string face;                   // "thps3:s2face19.bmp"
    std::vector<std::string> styles;    // "thps3:bam", in style_models.hpp's order
    std::array<std::string, 8> decks;   // "thps3:s2dze01n"; THPS2's created skaters' for one without
    std::array<const char*, 8> deck_names{};
};
using Table = std::array<Found, static_cast<std::size_t>(kCount)>;
[[nodiscard]] inline const char* keep(const std::string& text) {
    static std::set<std::string> texts;
    return texts.insert(text).first->c_str();
}
// The program's own: set at its start and after an import
inline Table& table() {
    static Table found;
    return found;
}
[[nodiscard]] inline const Found& found(int skater) { return table()[static_cast<std::size_t>(skater - kFirst)]; }
[[nodiscard]] inline bool there(int skater) { return is_new(skater) && found(skater).there; }
[[nodiscard]] inline const char* name(int skater) {
    if (!is_new(skater)) {
        return "Unknown skater";
    }
    return found(skater).name != nullptr ? found(skater).name : keep(std::string(of(skater).name) + of(skater).suffix);
}
// The number of a key whose skater can be played now, else `other`
[[nodiscard]] inline int playable(std::string_view key, int other) {
    const int skater = number(key);
    return there(skater) ? skater : other;
}

}  // namespace opentony::runtime::new_skaters
