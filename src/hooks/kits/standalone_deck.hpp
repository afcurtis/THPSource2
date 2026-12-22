// A deck of another skater or game on a player's board (plans PSXAssets.md A3; runtime/deck_pictures.hpp): Arcade's [Arcade] ImportedDecks and OT_DECK, the
// Split Screen's deck1 and deck2. Classic Mode and a Quick Start never have one.
#pragma once

#include <cstdint>
#include <string>

namespace opentony::kitdll {

// The deck's name for the Arcade menu's DECK row, "" when its picture is not there (a removed disc: the skater's own deck is ridden, the setting kept)
std::string deck_ref_name(const std::string& ref);

// HostOptions::board_picture
void deck_board_picture(std::uint32_t slot, std::uint32_t character, char (&name)[16]);

}  // namespace opentony::kitdll
