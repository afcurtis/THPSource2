// The cheats in play (standalone_cheats.cpp; the table: runtime/cheats.hpp)
#pragma once

#include "../../runtime/cheats.hpp"

#include <cstdint>

namespace opentony::kitdll {

void cheats_each_poll();        // every input poll, before the scores' and the stats'
cheats::State cheats_state();   // what the game holds now
std::uint64_t cheats_on();      // which are on now, a bit an id (cheats::bit), with the one-time ones used in this visit
bool cheats_stop_scores();      // one of them keeps scores, records and trophies from counting: the scores, stats, trophies and careers all ask this
void cheats_assume(std::uint64_t on);   // we switched these on ourselves: the banner waits for the first level

}  // namespace opentony::kitdll
