#!/usr/bin/env bash
# The vector-font sheets (plans fonts.md F2): every glyph of the 14 traced fonts, 1x original, 1x vector, 8x original, 8x vector; "N of M exact".
# Out: build/play/fonts/sheet/<FONT>.png and glyphs.tsv (key, layers, exact, curves, stairs, fallback, banded per glyph). A font with hints (F4) is also
# redrawn: its style and the faithful measure's worst ten on stdout, <FONT>_redraw.png (6x original above 6x redrawn) and <FONT>_fit.txt (each glyph's measure on a `measure` line).
# A third argument draws only those fonts: sheet.sh "" "" MAINF,INGAME1 (all of them take a minute).
set -euo pipefail
cd "$(dirname "$0")/../../.."
cmake --build build/native --target opentony_vector_font_test -j"$(nproc)" >/dev/null
OT_SHEET_FONTS="${3:-}" build/native/opentony_vector_font_test "${1:-build/assets/all-pkr/files/data}" "${2:-build/play/fonts/sheet}"
