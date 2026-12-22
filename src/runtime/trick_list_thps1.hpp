// THPS1's own tricks and each skater's set in it (plans PSXAssets.md A6b; docs/launcher/trick-sets.md "THPS1's tricks"), for the one trick list (trick_list.hpp).
//
// THPS1 has no trick scripts: a table in its program gives each trick an animation, points and a button, and code does the rest. The tables here are what that table
// says (names, buttons, points, the frames a grind is held at). The PC game's own data has all the rest, so no disc is needed: THPS2's SK2ANIM.PSX still holds most of
// THPS1's special animations, unused, and the three it dropped are in the THPS1 skaters' files in ALL.PKR.
#pragma once

#include "trick_list.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace opentony::runtime::trick_list {

// The tricks THPS2 lacks, for merge()'s `extras`; `read` gives a file of the game's data by its name ("hawk.psx"), empty for none. One whose animation cannot be read
// is left out. Launcher and game must pass the same (the list's hash)
std::vector<Extra> thps1_tricks(const std::function<Bytes(const std::string&)>& read);

// An animation of a THPS1 skater's file for THPS2's skeleton; no frames when the file is not the one that is known. `number` as in the file (0 to 77)
Animation thps1_animation(const Bytes& skater_file, std::string_view skater, int number);

struct Thps1Set {
    std::string_view skater;        // as in the launcher's kSkaterNames
    std::vector<Binding> stream;    // `trick`: THPS1's name of it, lower case
};
const std::vector<Thps1Set>& thps1_sets();

// What the list has for a THPS1 trick, best first: its own name, the name THPS2 or THPS3 has it under, last the nearest one of THPS2's (`stand_in`), for when it is not in the list
struct Thps1Name {
    std::string_view name;
    bool stand_in = false;
    bool told = false;   // unlike enough to be said under the editor
};
std::vector<Thps1Name> thps1_names(std::string_view trick);

}  // namespace opentony::runtime::trick_list
