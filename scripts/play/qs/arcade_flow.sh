#!/usr/bin/env bash
# Arcade Mode's flow headless (plans ArcadeMode.md, A3): bash scripts/play/qs/arcade_flow.sh [NAME]
# OT_ARCADE=1 boots New York under the Arcade menu (CAREER, COMPETITION, SPEED RUN, SINGLE SESSION, FREE SKATE: 2d1c470); the skater is held still under it with Left held 300 polls; then SINGLE SESSION -> NY City (a mode change through
# the shell), pause (CONTINUE, RETRY, SOUND LEVELS, END RUN: 2026-12-13) -> END RUN -> the results -> the end menu (RETRY, CHANGE LEVEL, QUIT) -> CHANGE LEVEL home
# (New York reloaded, the home opening in SINGLE SESSION's list on NY City) -> Back (the menu on SINGLE SESSION) -> its list -> Venice Beach, pause -> END RUN -> the end
# menu's QUIT home (on CAREER) -> down to COMPETITION -> the ladder's first level (Marseille since 55e49ac), the only one open with no arcade_competition.tsv. Checks the lines each step logs, that the skater did not move under the menu, and that the abandoned runs wrote no score. Output: build/play/qs/NAME/run.txt
set -u
cd "$(dirname "$0")/../../.."
name="${1:-arcade-flow}"
rm -f "build/play/qs/$name/arcade_competition.tsv"   # the ladder starts empty: Marseille alone is open
timeout 2400 .tools/venv/bin/python scripts/play/qs/run.py "$name" 3 free 7800 \
    450:left:300 740:down:2 755:down:2 770:down:2 785:enter:2 820:enter:2 1500:esc:2 1520:down:2 1540:down:2 1560:down:2 1580:enter:2 1800:enter:2 1900:down:2 1930:enter:2 2150:esc:2 2180:enter:2 2215:down:2 2245:enter:2 \
    2700:esc:2 2720:down:2 2740:down:2 2760:down:2 2780:enter:2 3000:enter:2 3100:down:2 3120:down:2 3140:enter:2 \
    3720:down:2 3840:enter:2 3890:enter:2 OT_ARCADE=1 >/dev/null 2>&1
run="build/play/qs/$name/run.txt"
fail=0
expect() {
    if grep -q -- "$1" "$run"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi
}
expect "options: quick start: free skate, level 3"
expect "options: arcade: status 0x41"
expect "options: arcade: mode 1 next"
expect "options: quick start: single session, level 3"
expect "options: arcade: status 0xe"
expect "options: quick start: single session, level 4"
# the end menu's CHANGE LEVEL: home (New York's free skate) before Venice Beach
if grep -o "quick start: [a-z ]*, level [0-9]*\|options: arcade: status 0x[0-9a-f]*" "$run" | uniq | tr '\n' '|' | grep -q "status 0xe|quick start: level select, level 3|options: arcade: status 0x8|options: arcade: status 0x0|quick start: free skate, level 3"; then echo "ok   end menu CHANGE LEVEL home"; else echo "FAIL end menu CHANGE LEVEL home"; fail=1; fi
# where the ways home land (2026-12-13): CHANGE LEVEL in the run's list on the level played, its Back the menu on the mode; QUIT the menu on CAREER
menus=$(grep -o "options: arcade: status 0xe,\|options: arcade: menu 0x4[12] on [A-Z ]*" "$run" | sed 's/options: arcade: //' | uniq | tr '\n' '|')
if echo "$menus" | grep -q "status 0xe,|menu 0x42 on NY CITY|menu 0x41 on SINGLE SESSION|menu 0x42 on NY CITY|menu 0x42 on VENICE BEACH|"; then echo "ok   CHANGE LEVEL opens SINGLE SESSION's list on NY City, Back the menu on SINGLE SESSION"; else echo "FAIL CHANGE LEVEL's landing: $menus"; fail=1; fi
if echo "$menus" | grep -q "menu 0x42 on VENICE BEACH|status 0xe,|menu 0x41 on CAREER|"; then echo "ok   QUIT opens the menu on CAREER"; else echo "FAIL QUIT's landing: $menus"; fail=1; fi
# the second run's END RUN, then the end menu's QUIT: a second shell trip home (0xe then 0x8)
if [ "$(grep -o "options: arcade: status 0x[0-9a-f]*" "$run" | awk '{print $4}' | uniq | tr '\n' ' ' | grep -o "0xe 0x8" | wc -l)" -ge 2 ]; then echo "ok   end menu QUIT home"; else echo "FAIL end menu QUIT home"; fail=1; fi
expect "options: quick start: level select, level 3 next"
expect "options: arcade: mode 0 next"
expect "options: arcade: mode 3 next"
expect "challenge: competition session on level 2 (a contest level), judged by its own thresholds"
# the skater under the boot menu: one place (a frame's push before it is put back is a few units of Q12 z at most)
places=$(grep "options: arcade: status 0x41, skater at" "$run" | head -12 | awk '{print $7, $8}' | sort -u | wc -l)
if [ "$places" -eq 1 ]; then echo "ok   the skater stood still under the menu (x, y)"; else echo "FAIL the skater moved under the menu ($places places)"; fail=1; fi
if grep -q "^scores: recorded\|^scores: wrote" "$run"; then echo "FAIL a left run wrote a score"; fail=1; else echo "ok   no score written for the runs left"; fi
exit $fail
