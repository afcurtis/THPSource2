// THPSource2 launcher: what a THPS1, THPS3 or THPS4 PSX disc gives besides its levels, by kind (plans PSXAssets.md A1; the kinds, their folders and
// tables: runtime/imported_assets.hpp; docs/PSX_ASSETS.md). Files are copied as the disc has them; decoding is for who uses them. import_ps1_levels
// (neversoft_wad.hpp) calls this; a kind that fails leaves the others and the levels.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "runtime/imported_assets.hpp"

namespace thpsource2 {

class DiscImage;
class NeversoftWad;

struct Ps1Disc {
    DiscImage& image;
    NeversoftWad& wad;
    const std::vector<std::uint8_t>& exe;   // the boot file (empty: unreadable)
    int set;                                // level_set.hpp kThps1 / kThps3 / kThps4
};

// The disc's own files (not CD.WAD's) a kind reads, as "X/HAWK.STR": what a zipped image must be unpacked for, and the import's size
std::vector<std::string> ps1_asset_disc_files(DiscImage& image, int set, unsigned kinds);
// Their bytes as the import writes them (songs: at most)
std::uint64_t ps1_asset_disc_bytes(DiscImage& image, int set, unsigned kinds);

// Reads every kind of `kinds` (bit(Kind)) the disc offers into `work`/<kind folder>, one after the other, and gives their manifest sections. A kind that fails, or
// is not asked for, is taken over from the import before it (`old`, "" for none) when that has it. `progress` gets the bytes of the disc files
// done so far; false stops: the function answers false
bool import_ps1_assets(const Ps1Disc& disc, unsigned kinds, const std::filesystem::path& work, const std::filesystem::path& old,
                       const std::function<bool(std::uint64_t)>& progress, std::string& manifest);

// What `imported_root`/<set folder> has of each kind
opentony::runtime::imported::States ps1_assets(const std::filesystem::path& imported_root, int set);
// Deletes one kind of an import (its folder and manifest section)
bool remove_ps1_asset(const std::filesystem::path& imported_root, int set, opentony::runtime::imported::Kind kind, std::string& error);

// The exe's tables, found by their shape (any region):
// - the roster: every place with eight deck pictures 0x20 apart (THPS1: "b1....NN.bmp"; THPS3/4 "s2d..NN..bmp"), with the skater's name and models before them.
//   Styles are as the exe names them, unchecked against the disc.
std::vector<opentony::runtime::imported::Skater> ps1_exe_roster(const std::vector<std::uint8_t>& exe, int set);
// - every deck picture with a name after it, lower case; owners from the roster
std::vector<opentony::runtime::imported::Deck> ps1_exe_decks(const std::vector<std::uint8_t>& exe, int set);
// - THPS3's and THPS4's song lengths, in sectors of one of COMPILED.XA's eight channels (-1: no song): rows of eight, a row starting where the longest of the row before
//   ends, so that the rows' longest add up to `channel_sectors`. Entry k is in channel k % 8. Empty when there is none
std::vector<std::int32_t> ps1_exe_songs(const std::vector<std::uint8_t>& exe, std::uint32_t channel_sectors);

}  // namespace thpsource2
