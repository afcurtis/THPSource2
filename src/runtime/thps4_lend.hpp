// A goal of THPS4's career that asks for a trick on none of the skater's buttons lends it for as long as the goal runs (plans PSXAssets.md A10): an entry in front of the
// player's trick table in play (TrickTable_BuildForPlayer's, trick_database.hpp). The trick set itself, the career record's binding block, is never touched, and the game
// builds the table from it again at every run, so nothing lent outlives a run whatever ends it. No engine calls.
#pragma once

#include "thps4_goals.hpp"
#include "trick_database.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace opentony::runtime::thps4 {

struct Lent {
    std::string name;                     // the database's
    std::vector<std::uint16_t> buttons;   // the recogniser's codes: 1..8 up down left right and the diagonals, 9 grab, 10 flip, 12 grind
    std::uint16_t source = 0;
    std::uint16_t descriptor = 0;
    bool special = false;                 // needs a full special meter
    bool own = false;                     // the skater has it: nothing is lent, these are his buttons for it
};

// What to tell of the goal's trick, `table` the player's own: none when no certain trick is asked for (a spin, a move, a grind or manual everyone has) or when an
// ordinary one is among the player's
[[nodiscard]] std::optional<Lent> lend(const TrickDatabase& tricks, std::span<const std::uint16_t> table, const Goal& goal);
// The table with the lent trick in front, so that it wins over the player's own on the same buttons; empty when it does not fit the game's 512 words
[[nodiscard]] std::vector<std::uint16_t> with_lent(std::span<const std::uint16_t> table, const Lent& lent);
// "RIGHT, RIGHT + FLIP"
[[nodiscard]] std::string buttons_text(const Lent& lent);
// The table's words up to its end mark, that one in
[[nodiscard]] std::size_t table_size(std::span<const std::uint16_t> table);

}  // namespace opentony::runtime::thps4
