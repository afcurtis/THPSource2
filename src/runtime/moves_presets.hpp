// The moves of the four games (plans PSXAssets.md A7): the switches, the presets and which of them a run plays by. Shared by the launcher (its Settings), the host
// (standalone_moves.cpp) and the runtime (moves.hpp); nothing of the game is reached here.
//
// A move of another game is a bit of its own and a row of kMoves: its key in the settings and in OT_MOVES_CUSTOM, its line on the settings pages, and the presets
// that have it. The launcher's switches, the custom list and the presets all read the table, so a new move is a bit, a row, and the code that asks moves::on(bit).
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace opentony::runtime::moves {

enum Bit : std::uint32_t {
    kManual = 1u << 0,     // THPS2's own; THPS1 has none
    kRevert = 1u << 1,     // THPS3
    kLevelOut = 1u << 2,   // THPS4
    kSpine = 1u << 3,      // THPS4
    kPivot = 1u << 4,      // THPS4
    kGrindExtend = 1u << 5,   // THPS4
    kLipExtend = 1u << 6,     // THPS4, with its balance on a lip
    kMultiFlip = 1u << 7,     // THPS4
    kPhysics = 1u << 9,       // THPS1, THPS3 and THPS4: the numbers of moves_numbers.hpp
};

struct Move {
    std::uint32_t bit;
    const char* key;      // [Game] MovesCustom, OT_MOVES_CUSTOM
    const char* label;
    const char* tip;
    std::uint8_t games;   // bit g - 1: THPS<g>'s preset has it
};

inline constexpr std::array kMoves{
    Move{kManual, "manual", "Manuals", "Manuals and nose manuals, the special ones too: Up, Down or Down, Up.", 0b1110},
    Move{kRevert, "revert", "Revert", "From THPS3: Switch (R2) as you land from vert. 100 points, and the combo goes on into a manual.", 0b1100},
    Move{kLevelOut, "level_out", "Level out", "From THPS4: Nollie or Switch (L2 or R2) in the air rights the skater, off a quarter pipe onto the deck too.", 0b1000},
    Move{kSpine, "spine_transfer", "Spine transfer", "From THPS4: Nollie or Switch (L2 or R2) in the air over a spine lands you on its other side. 1,000 points.", 0b1000},
    Move{kPivot, "pivot", "Pivot", "From THPS4: tap Switch (R2) in a manual to turn round into a nose manual, and back. 150 and 100 points.", 0b1000},
    Move{kGrindExtend, "grind_extension", "Grind extensions", "From THPS4: in a grind, a direction and Grind again changes to another grind on the same rail, and goes faster.", 0b1000},
    Move{kLipExtend, "lip_extension", "Lip extensions", "From THPS4: a lip trick is held by balance (Left and Right) until you jump, and a direction and Grind changes it to another one.", 0b1000},
    Move{kMultiFlip, "multi_flip", "Double and triple flips", "From THPS4: off a ramp, tap Flip two or three times for a double (5 times the points) or triple (10 times): Kickflip, Heelflip, Impossible, Pop Shove It.", 0b1000},
    Move{kPhysics, "speed_and_jump", "Speed and jump of the game", "The jumps, turns, speed limits and grind balance of the game the level is from. THPS1's are the ones that feel different.", 0b1101},
};

// The moves of THPS<game>
constexpr std::uint32_t preset(int game) noexcept {
    std::uint32_t bits = 0;
    for (const Move& m : kMoves) {
        bits |= game >= 1 && game <= 4 && (m.games >> (game - 1) & 1) != 0 ? m.bit : 0u;
    }
    return bits;
}
inline constexpr std::uint32_t kThps2 = preset(2);

// [Game] Moves, OT_MOVES: the launcher's Moveset row, with what each is under it
enum class Choice { thps1, thps2, thps3, thps4, match, custom };
inline constexpr std::array<const char*, 6> kChoiceKeys{"thps1", "thps2", "thps3", "thps4", "match", "custom"};
inline constexpr std::array<const char*, 6> kChoiceNames{"THPS1", "THPS2", "THPS3", "THPS4", "Match the level's game", "Custom"};

inline constexpr std::array<const char*, 6> kChoiceTexts{"No manuals, lower airs, slower turns.",
                                                          "The original: manuals, no reverts.",
                                                          "Adds reverts.",
                                                          "Adds spine transfers, level outs, pivots, and more grind, lip and flip tricks.",
                                                          "Each level plays like the game it came from.",
                                                          "Pick your own mix."};

constexpr Choice parse_choice(std::string_view key) noexcept {
    for (std::size_t k = 0; k < kChoiceKeys.size(); ++k) {
        if (key == kChoiceKeys[k]) {
            return static_cast<Choice>(k);
        }
    }
    return Choice::thps2;
}

// "manual,revert": the switches of a custom mix; a word that is no move is passed over
inline std::uint32_t parse_switches(std::string_view list) {
    std::uint32_t bits = 0;
    while (!list.empty()) {
        const std::size_t end = list.find(',');
        const std::string_view word = list.substr(0, end);
        for (const Move& m : kMoves) {
            bits |= word == m.key ? m.bit : 0u;
        }
        list = end == std::string_view::npos ? std::string_view{} : list.substr(end + 1);
    }
    return bits;
}
inline std::string format_switches(std::uint32_t bits) {
    std::string out;
    for (const Move& m : kMoves) {
        if ((bits & m.bit) != 0) {
            out += (out.empty() ? "" : ",") + std::string(m.key);
        }
    }
    return out;
}

// What a run plays by
struct Rules {
    std::uint32_t bits = kThps2;
    int game = 2;          // whose numbers a move that is in more than one game goes by (the revert's window and its drag); a custom mix: THPS4's
    std::string tag;       // the score file's `rules`: "" THPS2's moves, else thps1, thps3, thps4, custom
    int physics = 2;       // whose speed and jump (moves_numbers.hpp): with kPhysics the preset's game, in a custom mix the level's game; else THPS2's
    bool operator==(const Rules&) const = default;
};

// `level_game` 1..4 is the game the level is from (match). `forced` 1..4: that game's moves whatever the setting says (THPS4's CAREER), kLevelsGame: the level's
// (Arcade's other CAREERs), 0 none
inline constexpr int kLevelsGame = -1;
inline Rules resolve(Choice choice, std::uint32_t custom, int level_game, int forced = 0) {
    if (forced == 0 && choice == Choice::custom) {
        const int physics = (custom & kPhysics) != 0 && level_game >= 1 && level_game <= 4 ? level_game : 2;
        return custom == kThps2 ? Rules{custom, 2, {}} : Rules{custom, 4, "custom", physics};
    }
    int game = forced > 0 ? forced : forced == kLevelsGame || choice == Choice::match ? level_game : static_cast<int>(choice) + 1;
    if (game < 1 || game > 4) {
        game = 2;
    }
    return Rules{preset(game), game, game == 2 ? std::string() : "thps" + std::to_string(game), (preset(game) & kPhysics) != 0 ? game : 2};
}

// The score file's tag as the pages say it
inline std::string tag_game(std::string_view tag) {   // "THPS2", "THPS4", "Custom"
    if (tag.empty()) {
        return "THPS2";
    }
    if (tag == "custom") {
        return "Custom";
    }
    std::string name(tag);
    for (char& c : name) {
        c = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
    }
    return name;
}
inline std::string tag_name(std::string_view tag) { return tag_game(tag) + " moveset"; }

}  // namespace opentony::runtime::moves
