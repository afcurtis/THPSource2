// Custom pieces for the park editor (standalone_pieces.cpp; runtime/custom_pieces.hpp).
#pragma once

namespace opentony::kitdll {

// Reads a mod's Data\CustomPieces.ini and, when it has no mistakes, installs the editor's piece tables with its pieces added. The cold boot calls it after PCinit,
// before anything reads the tables.
void install_custom_pieces();

}  // namespace opentony::kitdll
