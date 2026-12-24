// The skaters of the THPS3 and THPS4 discs in the game (plans PSXAssets.md A5; runtime/new_skaters.hpp): each an identity laid over a spare row of its skater table.
// Arcade and the Split Screen only; without one chosen nothing here writes to the game.
#pragma once

#include <cstdint>

namespace opentony::kitdll {

// What the imports have of them, into runtime::new_skaters::table(): read_options, before anything takes a skater's number
void new_skaters_boot();

// The number a launch names (OT_QUICK_START, p2=) as it can be played: a new skater whose disc is not here is Tony Hawk
int new_skater_or_tony(int skater);

// A quick start's level select, before the characters are chosen (`second` -1: one player; `sets`: who has a trick set of the launcher's, written after). A new skater is laid over the row his player's are played on, with his own
// tricks in its career record, and the trick list those need is served; any other leaves the rows alone. row: the game's row for a skater's number then
// A THPS2 skater alone on the level gets his own tricks of another game the same way when OT_NEW_SKATERS has him (the launcher's "THPS4 Default"), until the next level select.
// game: the level's (1..4), for tricks that match it
void new_skaters_host(int first, int second, const bool (&sets)[2], int game);
const std::uint8_t (*lent_tricks())[0x35];   // those, null for none
int row_of_skater(int skater, int player);
int skater_of_row(int row);   // the skater a row holds in play: what every file and list knows him by. THPS2's rows are themselves

}  // namespace opentony::kitdll
