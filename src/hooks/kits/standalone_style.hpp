// A skater's style of another game (plans PSXAssets.md A4; runtime/style_models.hpp): Arcade's [Arcade] ImportedStyles, the Split Screen's style1 and style2.
// Classic Mode and a Quick Start never have one.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace opentony::kitdll {

// The styles of other games `row` has here: THPS1's from the game's own data, THPS3's and THPS4's where the disc is imported ("thps3:hawk2", in the lists' order)
std::vector<std::string> style_refs(int row);

// The settings name a style of another game for the player's skater and its files are here
bool style_there(std::uint32_t slot, std::uint32_t character);

// HostOptions::style_model
bool style_model(std::uint32_t slot, std::uint32_t character, char (&name)[16]);

}  // namespace opentony::kitdll
