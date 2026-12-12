#!/usr/bin/env bash
# Arcade Mode's in-game High Scores headless (plans ArcadeMode.md, A8): bash scripts/play/qs/arcade_boards.sh [NAME]
# A score file is made (two single sessions on NY City, one by TST, one on Venice Beach); OT_ARCADE=1 boots the home; HIGH SCORES -> SINGLE SESSION opens NY City's
# board (the level on screen) with both rows; Right twice goes to Venice Beach then Skatestreet (empty); Left back to Venice Beach; Esc the modes, Esc the main menu.
# Output: build/play/qs/NAME/run.txt
set -u
cd "$(dirname "$0")/../../.."
name="${1:-arcade-boards}"
seed="build/play/qs/${name}-seed.tsv"
printf '# THPSource2 scores v1\ndate\tmode\tlevel\tlevel_name\tskater\tskater_name\tinitials\tscore\n' > "$seed"
printf '2026-12-01 10:00:00\tsingle\t3\tNY City\t0\tTony Hawk\tZZZ\t90000\n' >> "$seed"
printf '2026-12-01 10:05:00\tsingle\t3\tNY City\t0\tTony Hawk\tTST\t50000\n' >> "$seed"
printf '2026-12-01 10:10:00\tsingle\t4\tVenice Beach\t0\tTony Hawk\tTST\t70000\n' >> "$seed"
file="Z:${PWD//\//\\}\\${seed//\//\\}"
timeout 2400 .tools/venv/bin/python scripts/play/qs/run.py "$name" 3 free 2600 \
    750:down:2 770:down:2 790:down:2 810:down:2 830:down:2 850:down:2 875:enter:2 900:down:2 930:enter:2 1000:right:2 1060:right:2 1120:left:2 1180:esc:2 1230:esc:2 \
    OT_ARCADE=1 "OT_SCORES_FILE=$file" >/dev/null 2>&1
run="build/play/qs/$name/run.txt"
fail=0
expect() {
    if grep -q -- "$1" "$run"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi
}
expect "options: arcade: status 0x45"
expect "options: arcade: status 0x46"
expect "scores: arcade board HIGH SCORES  SINGLE SESSION | NY CITY | 4 OF 19 | 2 rows | #1 ZZZ 90,000"
expect "scores: arcade board HIGH SCORES  SINGLE SESSION | VENICE BEACH | 5 OF 19 | 1 rows | #1 TST 70,000"
expect "scores: arcade board HIGH SCORES  SINGLE SESSION | SKATESTREET | 6 OF 19 | 0 rows"
# Back twice: the modes, then the main menu (the last status logged is the main menu's)
last=$(grep "options: arcade: status" "$run" | tail -1)
if echo "$last" | grep -q "status 0x41"; then echo "ok   back to the main menu"; else echo "FAIL back to the main menu ($last)"; fail=1; fi
if grep -q "^scores: recorded\|^scores: wrote" "$run"; then echo "FAIL a score was written"; fail=1; else echo "ok   nothing written"; fi
exit $fail
