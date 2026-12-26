// The moves of the four games (plans PSXAssets.md A7): the switches, the presets and which of them a run plays by. Shared by the launcher (its Settings), the host
// (standalone_moves.cpp) and the runtime (moves.hpp); nothing of the game is reached here.
//
// A move of another game is a bit of its own and a row of kMoves: its key in the log and the presets that have it. So a new move is a bit, a row, and the code that asks moves::on(bit).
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
    const char* key;      // the log's word
    std::uint8_t games;   // bit g - 1: THPS<g>'s preset has it
};

inline constexpr std::array kMoves{
    Move{kManual, "manual", 0b1110},
    Move{kRevert, "revert", 0b1100},
    Move{kLevelOut, "level_out", 0b1000},
    Move{kSpine, "spine_transfer", 0b1000},
    Move{kPivot, "pivot", 0b1000},
    Move{kGrindExtend, "grind_extension", 0b1000},
    Move{kLipExtend, "lip_extension", 0b1000},
    Move{kMultiFlip, "multi_flip", 0b1000},
    Move{kPhysics, "speed_and_jump", 0b1101},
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
enum class Choice { thps1, thps2, thps3, thps4, match };
inline constexpr std::array<const char*, 5> kChoiceKeys{"thps1", "thps2", "thps3", "thps4", "match"};
inline constexpr std::array<const char*, 5> kChoiceNames{"THPS1", "THPS2", "THPS3", "THPS4", "Match the level's game"};

inline constexpr std::array<const char*, 5> kChoiceTexts{"No manuals, lower airs, slower turns.",
                                                          "The original: manuals, no reverts.",
                                                          "Adds reverts.",
                                                          "Adds spine transfers, level outs, pivots, and more grind, lip and flip tricks.",
                                                          "Each level plays like the game it came from."};

constexpr Choice parse_choice(std::string_view key) noexcept {
    for (std::size_t k = 0; k < kChoiceKeys.size(); ++k) {
        if (key == kChoiceKeys[k]) {
            return static_cast<Choice>(k);
        }
    }
    return Choice::thps2;
}

// "manual,revert": the moves as the log says them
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
    int game = 2;          // whose numbers a move that is in more than one game goes by (the revert's window and its drag)
    std::string tag;       // the score file's `rules`: "" THPS2's moves, else thps1, thps3, thps4
    int physics = 2;       // whose speed and jump (moves_numbers.hpp): with kPhysics the preset's game; else THPS2's
    bool operator==(const Rules&) const = default;
};

// `level_game` 1..4 is the game the level is from (match)
inline Rules resolve(Choice choice, int level_game) {
    int game = choice == Choice::match ? level_game : static_cast<int>(choice) + 1;
    if (game < 1 || game > 4) {
        game = 2;
    }
    return Rules{preset(game), game, game == 2 ? std::string() : "thps" + std::to_string(game), (preset(game) & kPhysics) != 0 ? game : 2};
}

// The score file's tag as the pages say it
inline std::string tag_game(std::string_view tag) {   // "THPS2", "THPS4"
    if (tag.empty()) {
        return "THPS2";
    }
    std::string name(tag);
    for (char& c : name) {
        c = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
    }
    return name;
}
inline std::string tag_name(std::string_view tag) { return tag_game(tag) + " moveset"; }

}  // namespace opentony::runtime::moves
