#!/usr/bin/env bash
# The fitted outline of a hinted font's glyphs over their pixels, beside the redraw, at 24x (plans fonts.md F4b): for writing font_hints.
# zoom.sh FONT OUT.png INDEX... (FONT: INGAME1, read from build/assets/all-pkr/files/data/FONT.FNT); the vertices print on stdout.
set -euo pipefail
cd "$(dirname "$0")/../../.."
C=src/launcher/thpsource2/core
mkdir -p build/play/fonts
cmake --build build/native --target opentony_vector_font_test -j"$(nproc)" >/dev/null   # regenerates the embedded hints
g++ -std=c++20 -O2 -I"$C" -Isrc -Ibuild/native/generated/font_hints scripts/play/fonts/zoom.cpp "$C/vector_font.cpp" "$C/font_style.cpp" \
    "$C/font_redraw.cpp" "$C/png.cpp" -lz -o build/play/fonts/zoom
font="$1"
shift
build/play/fonts/zoom "build/assets/all-pkr/files/data/$font.FNT" "$@"
