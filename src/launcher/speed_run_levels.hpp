#pragma once

// The levels a Goals Speed Run can be played on: the ones with goals of their own (Hangar, School II, New York City, Venice Beach, Philadelphia).
// One list for the launcher (core/settings.cpp speed_run_level) and the game (hooks/kits/standalone_challenge.cpp speed_run_level).
namespace opentony {

constexpr bool speed_run_level(int level) { return level == 0 || level == 1 || level == 3 || level == 4 || level == 6; }

}  // namespace opentony
