#!/usr/bin/env bash
# Two careers (docs/ARCADE_MODE.md): Classic Mode's saves do not count in Arcade. bash scripts/play/qs/arcade_two_careers.sh [NAME [SAVES_FOLDER]]
# Its own Saves folder: a copy of SAVES_FOLDER's *.tsv (none: empty) and a made CLASSIC.SAV (Tony Hawk: Philadelphia's ten goals and cash, silver at Marseille, gold at
# Skatestreet; Bob Burnquist: School II's first three goals). OT_ARCADE=1: CAREER's page, back, PROGRESS on Tony Hawk, then six skaters right (Bucky Lasek).
# Checked: PROGRESS and the career file have none of it (without SAVES_FOLDER), the .SAV byte for byte the same. Output: build/play/qs/NAME/run.txt, frame_*.png, build/play/qs/NAME-data (the folder after the run)
set -u
cd "$(dirname "$0")/../../.."
name="${1:-arcade-two-careers}"
wine() { local path="$PWD/$1"; echo "Z:${path//\//\\}"; }
data="build/play/qs/${name}-data"
mkdir -p "$data"
rm -f "$data"/*.tsv "$data"/*.SAV
[ -z "${2:-}" ] || cp "$2"/*.tsv "$data/"
.tools/venv/bin/python - "$data/CLASSIC.SAV" <<'PY'
import struct
import sys
from pathlib import Path

b = bytearray(0x2000)
b[:4] = b"SC\x12\x01"
struct.pack_into("<I", b, 0x200, 0x101500)


def level(skater: int, row: int, word: int, cash: int = 0) -> None:
    record = 0x200 + 4 + skater * 0x104
    struct.pack_into("<H", b, record + 0x0C + row * 2, word)
    struct.pack_into("<I", b, record + 0x44 + row * 8, cash)


level(0, 2, 0x1800)
level(0, 5, 0x1C00)
level(0, 6, 0x3FF, 0xFFFFFFFF)
level(1, 1, 0x007)
Path(sys.argv[1]).write_bytes(b)
PY
before=$(sha256sum < "$data/CLASSIC.SAV")
right=(); for k in 0 1 2 3 4 5; do right+=("$((1100 + k * 30)):right:2"); done
timeout 2400 .tools/venv/bin/python scripts/play/qs/shots.py "$name" 3 free 2900 800:1340:20 750:enter:2 860:esc:2 \
    920:down:2 940:down:2 960:down:2 980:down:2 1000:down:2 1015:down:2 1040:enter:2 "${right[@]}" \
    OT_ARCADE=1 "OT_SCORES_FILE=$(wine "$data/highscores.tsv")" "OPENTONY_SAVES_DIR=$(wine "$data")" "OT_IMPORT_DIR=$(wine build/thps4-import)" >/dev/null 2>&1
run="build/play/qs/$name/run.txt"
fail=0
expect() {
    if grep -qE -- "$1" "$run"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi
}
expect "career: progress read"
[ -n "${2:-}" ] || expect "progress: skater 0 Tony Hawk .* THPS2 0/50 0/3"
expect "progress: skater 6 "
if [ -z "${2:-}" ] && grep -qE "^[0-9]" "$data/arcade_career.tsv" 2>/dev/null; then echo "FAIL the career file has goals"; fail=1; else echo "ok   the career file has nothing of the save"; fi
if [ "$before" = "$(sha256sum < "$data/CLASSIC.SAV")" ]; then echo "ok   the save as it was"; else echo "FAIL the save changed"; fail=1; fi
grep -E "CRASH|FATAL|ASSERT" "$run" && fail=1
grep -E "career:|progress:|TO BEAT for mode 4" "$run"
exit $fail
