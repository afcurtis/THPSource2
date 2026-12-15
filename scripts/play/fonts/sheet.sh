#!/usr/bin/env bash
# The vector-font sheets (plans fonts.md F2): every glyph of the 14 traced fonts, 1x original, 1x vector, 8x original, 8x vector; "N of M exact".
# Out: build/play/fonts/sheet/<FONT>.png and glyphs.tsv (key, layers, exact, curves, stairs, fallback, banded per glyph).
set -euo pipefail
cd "$(dirname "$0")/../../.."
cmake --build build/native --target opentony_vector_font_test -j"$(nproc)" >/dev/null
build/native/opentony_vector_font_test "${1:-build/assets/all-pkr/files/data}" "${2:-build/play/fonts/sheet}"
