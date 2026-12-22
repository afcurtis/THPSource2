#!/usr/bin/env bash
# Arcade Mode's in-game PROGRESS headless (A8's High Scores; LEVELS and SKATERS since 2026-12-20): bash scripts/play/qs/arcade_boards.sh [NAME]
# A score folder of its own is made: two single sessions on NY City (one by TST), one on Venice Beach; Tony Hawk's career with 6 goals on NY City and a
# gold on Skatestreet; an old ladder file (retired, ClassicCareer.md C4) nothing may read or write. OT_ARCADE=1 boots the home; PROGRESS opens its submenu; LEVELS opens NY City's page (the level on screen); Right twice goes to Venice
# Beach then Skatestreet (no career goals: four rows); Left back to Venice Beach; Esc the submenu; Down, Enter: SKATERS on Tony Hawk; Right: Bob Burnquist;
# Esc twice: the main menu.
# Output: build/play/qs/NAME/run.txt
set -u
cd "$(dirname "$0")/../../.."
name="${1:-arcade-boards}"
data="build/play/qs/${name}-data"
mkdir -p "$data"
seed="$data/highscores.tsv"
printf '# THPSource2 scores v1\ndate\tmode\tlevel\tlevel_name\tskater\tskater_name\tinitials\tscore\n' > "$seed"
printf '2026-12-01 10:00:00\tsingle\t3\tNY City\t0\tTony Hawk\tZZZ\t90000\n' >> "$seed"
printf '2026-12-01 10:05:00\tsingle\t3\tNY City\t0\tTony Hawk\tTST\t50000\n' >> "$seed"
printf '2026-12-01 10:10:00\tsingle\t4\tVenice Beach\t0\tTony Hawk\tTST\t70000\n' >> "$seed"
printf '# THPSource2 arcade career v2\nskater\tlevel\tgoals\tcash0\tcash1\n0\t3\t63\t0\t0\n0\t5\t1024\t0\t0\n' > "$data/arcade_career.tsv"
printf '# THPSource2 arcade competition v1\nskater\tlevel\tmedal\n0\t3\t3\n' > "$data/arcade_competition.tsv"
cp "$data/arcade_competition.tsv" "$data/ladder-before.tsv"
file="Z:${PWD//\//\\}\\${seed//\//\\}"
timeout 2400 .tools/venv/bin/python scripts/play/qs/run.py "$name" 3 free 3200 \
    750:down:2 770:down:2 790:down:2 810:down:2 830:down:2 875:enter:2 930:enter:2 1000:right:2 1060:right:2 1120:left:2 1180:esc:2 \
    1240:down:2 1270:enter:2 1340:right:2 1400:esc:2 1460:esc:2 \
    OT_ARCADE=1 "OT_SCORES_FILE=$file" >/dev/null 2>&1
run="build/play/qs/$name/run.txt"
fail=0
expect() {
    if grep -q -- "$1" "$run"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi
}
expect "options: arcade: status 0x45"
expect "options: arcade: status 0x46"
expect "scores: arcade board LEVELS | NY CITY | 4 OF 19 | 5 rows | #1 ZZZ 90,000"
expect "scores: arcade board LEVELS | VENICE BEACH | 5 OF 19 | 5 rows | #1 TST 70,000"
expect "scores: arcade board LEVELS | SKATESTREET | 6 OF 19 | 4 rows | #1 NAH 20,000"   # no runs there: the house row (2026-12-20); no career goals
expect "progress: skater 0 Tony Hawk | goals 6 | levels 0 | medals 1/0/0 | cash [0-9]* + 19000"
expect "progress: skater 1 Bob Burnquist | goals 0 | levels 0 | medals 0/0/0 | cash 0 + 0"
if cmp -s "$data/arcade_competition.tsv" "$data/ladder-before.tsv"; then echo "ok   the old ladder file untouched"; else echo "FAIL the old ladder file untouched"; fail=1; fi
# Back twice: the main menu (the last status logged is the main menu's)
last=$(grep "options: arcade: status" "$run" | tail -1)
if echo "$last" | grep -q "status 0x41"; then echo "ok   back to the main menu"; else echo "FAIL back to the main menu ($last)"; fail=1; fi
if grep -q "^scores: recorded\|^scores: wrote" "$run"; then echo "FAIL a score was written"; fail=1; else echo "ok   nothing written"; fi
exit $fail
