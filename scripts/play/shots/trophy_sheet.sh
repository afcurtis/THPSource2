#!/bin/bash
# trophy_sheet.sh [OUTDIR]: contact sheets of the trophies' pictures (src/launcher/trophy_art.hpp), a few seconds, no game and no Wine.
# OUTDIR (default build/play/shots/trophies): grades_dark/light.png (the four cups at 160, 64 and 32 px: earned, locked, without an emblem) and
# emblems_160/64/32.png (every emblem, earned and beside it locked, in the order printed). Look at emblems_64 and at the 32 px cups of grades_*.
set -e
cd "$(dirname "$0")/../../.."
cmake --build build/native --target opentony_trophy_art_test > /dev/null
build/native/opentony_trophy_art_test --sheet "${1:-build/play/shots/trophies}"
