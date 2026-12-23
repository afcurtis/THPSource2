// The trophy card in the game's picture (standalone_trophy_card.cpp), in the video DLL
#pragma once

#ifdef _WIN32
#include <windows.h>
#else
#include "win32_posix.h"
#endif

namespace trophycard {

// At the start, with a renderer: nothing without OT_TROPHIES and OT_TROPHY_POPUPS=1, or with OT_HIDE_HUD
void start(HMODULE kits, bool frame_counter);
// At each present shown, just before it, on the game's thread
void on_present();
void after_present();   // and just after it: the tests' pictures
// The card's lower edge in the 480 lines of the picture, 0 when none is up: the screenshot's mark goes under it
float bottom();

}  // namespace trophycard
