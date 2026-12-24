// Button prompts (plans LaunchFixes.md M4c): the game's texts name the button that does it on the device used last, the pad's as a picture (button_prompts.hpp). Only with
// OT_BUTTON_ICONS=auto|xbox|playstation|nintendo|psx; without it, or off, every text is retail's.
#pragma once

#include "../../hal/input.h"

namespace opentony::kitdll {

void prompts_install();   // reads OT_BUTTON_ICONS and sets the hooks of HostOptions (standalone_options.cpp)
// Each poll: the controllers of the players (-1 none), and whether player one's was used last
void prompts_each_poll(const OtHalInputState& state, int pad_one, int pad_two, bool pad_one_in_use);

}  // namespace opentony::kitdll
