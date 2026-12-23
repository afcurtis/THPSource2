// The merged trick list in play (plans PSXAssets.md A6; runtime/trick_list.hpp): when a trick set of the launcher's holds a trick of an imported disc, the game is
// given THPS2's TRICKS.BIN and SK2ANIM.PSX with the discs' tricks behind its own, made in memory at the boot. Otherwise it reads its own two files.
#pragma once

#include <cstdint>
#include <span>

namespace opentony::kitdll {

// OT_TRICK_LIST=<8 hex digits>: a trick set of this run holds a trick past THPS2's own; the number is the merged list's `hash` as the launcher made it, so that a
// record's index means the same trick here. Unset: THPS2's own list
bool trick_list_named();
// Makes the list and serves its two files. The cold boot calls it before anything reads them; nothing without OT_TRICK_LIST and a trick set
void install_trick_list();
// The merged list has all of these tricks (from the discs' files as they are now)
bool trick_list_has(std::span<const char* const> names);
// A THPS4 CAREER run is played with the merged list whatever the trick set holds; off, the game's own files again. Between two levels only: neither file is loaded then
void career_trick_list(bool on);
// The level about to load has a new skater with tricks past THPS2's own (standalone_new_skaters.cpp): `hash` is the merged list's they are numbered in, 0 for no such
// skater. True: that list is in play. As career_trick_list, between two levels only
bool new_skater_trick_list(std::uint32_t hash);
bool past_thps2(const std::uint8_t (&block)[0x35]);                // the block has such a trick
void own_tricks(std::uint8_t (&block)[0x35], bool list);           // the block without the records the list in play lacks (`list` false: THPS2's own)
// The pivots' animations of the merged bank for the level about to load, or not (then the game's own bank is served, unless the set has the merged one)
void pivot_animations(bool on);
// A binding block with the records the list in play does not have taken out (every one past THPS2's when the merged list could not be made)
void usable_tricks(std::uint8_t (&block)[0x35]);
// TRICKS.BIN's size as the game has it loaded
std::uint32_t tricks_image_size();

}  // namespace opentony::kitdll
