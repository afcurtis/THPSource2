// The moves of the four games in play (plans PSXAssets.md A7; runtime/moves_presets.hpp the switches and presets, runtime/moves.hpp what they do): Arcade and the
// Split Screen (one setting for both players). Classic Mode always has THPS2's, a quick start too unless OT_MOVES is given by hand (the play scripts).
#pragma once

#include "../../runtime/moves_presets.hpp"

#include <cstdint>
#include <string>

namespace opentony::kitdll {

// OT_MOVES (moves_presets.hpp kChoiceKeys) and OT_MOVES_CUSTOM ("manual,revert"): the start's choice. never in Classic Mode
void moves_install();
// Arcade's Settings: the choice from now on
void moves_choose(runtime::moves::Choice choice, std::uint32_t custom);
// A mode that is always played with one game's moves whatever the setting says (1..4; moves::kLevelsGame the level's; 0 none): Arcade's CAREER
void moves_force(int game);
// The level in play's rules put in the runtime's options; every poll
void moves_each_poll();
// The score file's `rules` of a run on a level (its id in the files, scores.hpp): "" THPS2's moves
std::string moves_tag(int file_level);

}  // namespace opentony::kitdll
