// What the standalone's file backend (standalone_files.cpp) offers the other standalone modules.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace opentony::kitdll {

// Finds the mods (docs/HOOKS.md, "Mods") once; later calls do nothing. The file backend calls it at the first open; a module that looks up a mod's file before
// then (standalone_pieces.cpp, at boot) calls it first.
void configure_mod_overlay();

// The file the game last opened for its menu pointer's arrow (lti\mcursor.bmp, NetGame::mouse_load_cursors), a mod's replacement included; empty before that.
// standalone_platform.cpp gives the desktop pointer the same picture.
const std::string& cursor_bitmap_path();

// The bytes of a game file as the backend would find it (a mod's in front, else the data folder's)
bool read_data_file(const std::string& name, std::vector<std::uint8_t>& bytes);

// A file made in memory, opened by this name (any folder) from now on; a second call replaces it, no bytes takes it back
void provide_file(const std::string& name, std::vector<std::uint8_t> bytes);

}  // namespace opentony::kitdll
