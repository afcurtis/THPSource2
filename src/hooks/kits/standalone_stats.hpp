// The stats collector (standalone_stats.cpp; docs/LAUNCHER.md, "Stats"). Nothing happens without OT_STATS_FILE.
#pragma once

#include "arcade_results.hpp"

namespace opentony::kitdll {

void stats_each_poll();   // every input poll (from options_each_poll): installs the collector at the first, then feeds it what the game's memory says (reads only)
void stats_shutdown();
bool stats_highlights(arcade_results::Highlights& out);   // the open visit's (else the last one's) highlights for an Arcade results screen; false without the collector    // the program ends: a visit still open is written

}  // namespace opentony::kitdll
