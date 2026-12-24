// The stats collector (standalone_stats.cpp; docs/LAUNCHER.md, "Stats"). Nothing happens without OT_STATS_FILE.
#pragma once

#include "arcade_results.hpp"

#include <string>
#include <utility>

namespace opentony::kitdll {

void stats_each_poll();   // every input poll (from options_each_poll): installs the collector at the first, then feeds it what the game's memory says (reads only)
void stats_shutdown();
std::pair<int, int> stats_game_gaps(int skater, int game);   // PROGRESS's GAPS: a skater's gaps in a game (1..4: THPS1..THPS4) and all it has (stats.hpp game_gaps); 0, 0 without the stats file
bool stats_highlights(arcade_results::Highlights& out);   // the open visit's (else the last one's) highlights for an Arcade results screen; false without the collector    // the program ends: a visit still open is written

// A gold line and a name under it in the middle of the picture for a moment, as "NEW GAP!" (it takes that message's place): the trophies' way without a font for their card
bool message_in_play_possible();   // a level in play, not paused, its message letters loaded
void message_in_play(const std::string& head, const std::string& name);

}  // namespace opentony::kitdll
