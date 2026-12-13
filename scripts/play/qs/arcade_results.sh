#!/usr/bin/env bash
# Arcade Mode's results screen headless (plans ArcadeMode.md, A6): bash scripts/play/qs/arcade_results.sh [NAME]
# OT_ARCADE=1 boots the home; SPEED RUN -> NY City (the cursor's level), PLAY; OT_SPEED_RUN_TEST gives every goal after 1 s, the run ends, the results screen comes up
# (status 0x44) with an initials entry (#1 of 1); Up twice steps the first letter (TST -> VST), Right, Down (VRT), Enter closes it, the run is written with VRT, the end menu follows. Then the free skate card (OT_STATS_FILE, 30 s skated, pause -> END RUN, the end menu's QUIT: the card, then home).
# The speed run's test switch also sets the goals-got count and adds $1000 as a real goal would: no level goals screen, the cash taken back
# from the career record but counted in the stats file (OT_STATS_FILE) as cash=1000.
# Output: build/play/qs/NAME/run.txt
set -u
cd "$(dirname "$0")/../../.."
name="${1:-arcade-results}"
rm -f "build/play/qs/$name/stats.tsv"
sr_stats="Z:${PWD//\//\\}\\build\\play\\qs\\${name}\\stats.tsv"
timeout 2400 .tools/venv/bin/python scripts/play/qs/run.py "$name" 3 free 3400 \
    750:down:2 770:down:2 790:down:2 820:enter:2 860:enter:2 1400:up:2 1450:up:2 1500:right:2 1550:down:2 1650:enter:2 OT_ARCADE=1 OT_SPEED_RUN_TEST=60 "OT_STATS_FILE=$sr_stats" >/dev/null 2>&1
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
# a speed run earns no cash and skips the level goals screen (the test switch also sets the goals-got count and adds $1000, as a real goal would)
expect "speed run: the run's cash is not kept (\$1000 taken back"
if grep -q "options: arcade: status 0xb," "$run"; then echo "FAIL the level goals screen came up"; fail=1; else echo "ok   no level goals screen"; fi
# ... but the stats (the launcher's stats and progress) still count it
if grep -q "cash=1000" "build/play/qs/$name/stats.tsv"; then echo "ok   the stats count the run's cash"; else echo "FAIL the stats count the run's cash"; fail=1; fi
# the free skate card: FREE SKATE -> New York (the level on screen: play on), 30 s and more skated, pause -> END RUN (the pause is CONTINUE, RETRY, SOUND LEVELS, END RUN
# since 2026-12-13), the end menu (RETRY, CHANGE LEVEL, QUIT) -> QUIT: the card, Enter, home
card="${name}-card"
stats="Z:${PWD//\//\\}\\build\\play\\qs\\${card}\\stats.tsv"
timeout 2400 .tools/venv/bin/python scripts/play/qs/run.py "$card" 3 free 7600 \
    750:down:2 770:down:2 800:enter:2 850:enter:2 3000:esc:2 3050:down:2 3100:down:2 3150:down:2 3200:enter:2 3300:down:2 3350:down:2 3400:enter:2 3550:enter:2 OT_ARCADE=1 "OT_STATS_FILE=$stats" >/dev/null 2>&1
run="build/play/qs/$card/run.txt"
expect "scores: arcade results: FREE SKATE  NY CITY | NO COMBO"
expect "scores: arcade results closed after"
# QUIT's shell trip home (status 0x8) after the card
if grep -A10 "scores: arcade results closed after" "$run" | grep -q "options: arcade: status 0x8,"; then echo "ok   home after the card"; else echo "FAIL home after the card"; fail=1; fi
exit $fail
