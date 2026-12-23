#!/usr/bin/env bash
# Arcade Mode's CAREER headless (plans ArcadeMode.md, A11): bash scripts/play/qs/arcade_career.sh [NAME]
# Run 1, no progress file: OT_ARCADE=1 boots the home with the cursor on CAREER; Enter, Enter: The Hangar (the first open level), a 2-minute career run;
# OT_CAREER_TEST gives five goals 60 polls in; the run ends on the game's goals screen (0xb, strike-out), Enter, and its score is written silently; the file holds the mask.
# Run 2, the same file: CAREER's cursor starts on The Hangar (open, not complete), Down is School II (now open), Enter plays it; the Hangar's goals were read back.
# Output: build/play/qs/NAME/run.txt, build/play/qs/NAME/arcade_career.tsv
set -u
cd "$(dirname "$0")/../../.."
name="${1:-arcade-career}"
out="build/play/qs/$name"
mkdir -p "$out"
rm -f "$out/arcade_career.tsv"
fail=0
expect() {
    if grep -q -- "$1" "$run"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi
}
timeout 2400 .tools/venv/bin/python scripts/play/qs/run.py "$name" 3 free 11000 750:enter:2 800:enter:2 5100:enter:2 OT_ARCADE=1 OT_CAREER_TEST=60:0x1f >/dev/null 2>&1
run="$out/run.txt"
expect "challenge: career: progress starts empty"
expect "options: quick start: career, level 0"
expect "challenge: career: level 0 has 5 of 10 goals"
expect "scores: arcade CAREER run written silently"
expect "scores: recorded career The Hangar"
if grep -qP "^\d+\t0\t31\t" "$out/arcade_career.tsv"; then echo "ok   the file holds The Hangar's five goals"; else echo "FAIL the progress file"; fail=1; fi
cp "$out/run.txt" "$out/run1.txt"
timeout 2400 .tools/venv/bin/python scripts/play/qs/run.py "$name" 3 free 3000 750:enter:2 800:down:2 850:enter:2 OT_ARCADE=1 >/dev/null 2>&1
expect "challenge: career: progress read"
# the two lines (2026-12-23): this level and what opens next, then the game's totals with its cash, from the file's masks: the Hangar's goals 0..4 ($100 + 200 + 500 + 150 + 150)
total='TOTAL  GOALS 5\( OF \|/\)50  GOLD 0\( OF \|/\)3   \$1,100$'
expect "scores: arcade TO BEAT for mode 4, level 0: GOALS 5\( OF \|/\)10   NEXT: MARSEILLE, \$3,000, $total"
expect "scores: arcade TO BEAT for mode 4, level 1: GOALS 0\( OF \|/\)10   NEXT: MARSEILLE, \$3,000, $total"
expect "options: quick start: career, level 1"
expect "challenge: career: a CAREER run on level 1 (0 of 10 goals got)"
exit $fail
