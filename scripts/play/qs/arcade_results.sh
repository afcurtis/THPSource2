#!/usr/bin/env bash
# Arcade Mode's results screen headless (plans ArcadeMode.md, A6): bash scripts/play/qs/arcade_results.sh [NAME]
# OT_ARCADE=1 boots the home; SPEED RUN -> NY City (the cursor's level), PLAY; OT_SPEED_RUN_TEST gives every goal after 1 s, the run ends, the results screen comes up
# (status 0x44) with an initials entry (#1 of 1); Up twice steps the first letter (TST -> VST), Right, Down (VRT), Enter closes it, the run is written with VRT, the end menu follows. Then the free skate card (OT_STATS_FILE, 30 s skated, pause -> CHANGE LEVEL: then the modes list, A10).
# Output: build/play/qs/NAME/run.txt
set -u
cd "$(dirname "$0")/../../.."
name="${1:-arcade-results}"
timeout 2400 .tools/venv/bin/python scripts/play/qs/run.py "$name" 3 free 3400 \
    750:down:2 770:down:2 790:down:2 820:enter:2 860:enter:2 1400:up:2 1450:up:2 1500:right:2 1550:down:2 1650:enter:2 OT_ARCADE=1 OT_SPEED_RUN_TEST=60 >/dev/null 2>&1
run="build/play/qs/$name/run.txt"
fail=0
expect() {
    if grep -q -- "$1" "$run"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi
}
expect "options: quick start: goals speed run, level 3"
expect "scores: run held for the Arcade results"
expect "scores: arcade results: SPEED RUN  NY CITY | 0:01.00 | #1 OF 1 | initials entry | splits 10"
expect "options: arcade: status 0x44"
expect "scores: arcade results closed ('VRT')"
expect "scores: recorded speedrun_cash NY City"
expect "'VRT'"
if grep -q "0:1000;1:1000" "build/play/qs/$name/highscores.tsv"; then echo "ok   splits written"; else echo "FAIL splits written"; fail=1; fi
expect "options: arcade: status 0xe"
# the free skate card: FREE SKATE -> New York (the level on screen: play on), 30 s and more skated, pause -> CHANGE LEVEL: the card, Enter, the modes list (A10)
card="${name}-card"
stats="Z:${PWD//\//\\}\\build\\play\\qs\\${card}\\stats.tsv"
timeout 2400 .tools/venv/bin/python scripts/play/qs/run.py "$card" 3 free 7200 \
    750:down:2 770:down:2 800:enter:2 850:enter:2 3000:esc:2 3050:down:2 3100:down:2 3150:enter:2 3300:enter:2 OT_ARCADE=1 "OT_STATS_FILE=$stats" >/dev/null 2>&1
run="build/play/qs/$card/run.txt"
expect "scores: arcade results: FREE SKATE  NY CITY | NO COMBO"
expect "scores: arcade results closed after"
# CHANGE LEVEL's modes list after the card: status 0x41 next
if grep -A1 "scores: arcade results closed after" "$run" | grep -q "options: arcade: status 0x41"; then echo "ok   the modes list after the card"; else echo "FAIL the modes list after the card"; fail=1; fi
exit $fail
