#!/bin/bash
# button_sheet.sh [OUTDIR]: every controller button the game's prompts can show (src/runtime/button_art.hpp), no game and no Wine, a few seconds.
# OUTDIR (default build/play/shots/buttons): buttons_720p.png and buttons_4k.png, at the heights a line of text gives them there; rows Xbox, PlayStation,
# Nintendo, then the d-pad and sticks, then two rows of the Original PSX set from the game's own files and two of what stands in for them; on dark, then on light.
set -e
cd "$(dirname "$0")/../../.."
cmake --build build/native --target opentony_button_prompts_test > /dev/null
build/native/opentony_button_prompts_test --sheet "${1:-build/play/shots/buttons}" build/assets/all-pkr/files/data
