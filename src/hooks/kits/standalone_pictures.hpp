// The imported discs' loading pictures and pick-up models (plans PSXAssets.md A11): HostOptions::loading_picture and level_items, set in Arcade, Split Screen and the
// quick starts only. A file that is not there leaves the game's own.
#pragma once

#include <cstdint>

namespace opentony::kitdll {

// The game (1..4) the level in play is from; a park is THPS2's, whatever level was played before it
int game_in_play();
bool loading_picture(std::int32_t level, bool park, bool checklist, char (&name)[16], bool& own_text);
std::uint32_t level_items(std::int32_t level, char (&name)[16]);

}  // namespace opentony::kitdll
