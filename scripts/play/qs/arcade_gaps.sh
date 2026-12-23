#!/usr/bin/env bash
# Arcade's GAP ATTACK headless (plans gapattack.md, G2): bash scripts/play/qs/arcade_gaps.sh [NAME]
# OT_ARCADE=1 boots the home (CAREER, SPEED RUN, SINGLE SESSION, GAP ATTACK, ...); GAP ATTACK -> NY City. OT_GAP_TEST=14 gives the level's first 14 gaps after a second;
# pause -> END RUN: the results (an entry, #1), Up and Enter: the gaps page, Down scrolls, Enter: the end menu, RETRY: a run from 0 with the same again, END RUN, QUIT home (on
# CAREER), down to GAP ATTACK: its list has the score to beat. The score file has the two lines, mode "gaps", and nothing for another board; the stats file no points from it.
# Output: build/play/qs/NAME/run.txt, frame_*.png
set -u
cd "$(dirname "$0")/../../.."
name="${1:-arcade-gaps}"
mkdir -p "build/play/qs/$name"
rm -f "build/play/qs/$name/stats.tsv" "build/play/qs/$name/highscores.tsv"
wine() { local path="$PWD/$1"; echo "Z:${path//\//\\}"; }
timeout 2400 .tools/venv/bin/python scripts/play/qs/shots.py "$name" 3 free 9400 "${SHOTS:-780,900,1500,1600,1700,1900,2050,2100,2150,2250,4000,4100,4200,4300,4400,4500}" \
    740:down:2 755:down:2 770:down:2 800:enter:2 850:enter:2 \
    1600:esc:2 1620:down:2 1640:down:2 1660:down:2 1680:enter:2 1900:up:2 2000:enter:2 2100:down:2 2200:enter:2 2400:enter:2 \
    3100:esc:2 3120:down:2 3140:down:2 3160:down:2 3180:enter:2 3400:enter:2 3500:enter:2 3600:down:2 3620:down:2 3640:enter:2 \
    4250:down:2 4265:down:2 4280:down:2 4310:enter:2 \
    OT_ARCADE=1 OT_GAP_TEST=14 OT_INITIALS=TST "OT_SCORES_FILE=$(wine "build/play/qs/$name/highscores.tsv")" "OT_STATS_FILE=$(wine "build/play/qs/$name/stats.tsv")" >/dev/null 2>&1
run="build/play/qs/$name/run.txt"
fail=0
expect() {
    if grep -qE -- "$1" "$run"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi
}
expect "options: arcade: menu 0x41 on GAP ATTACK"
expect "options: arcade: mode 5 next"
expect "gap attack: the run starts, [0-9]+ gaps"
expect "gap attack: 14 of [0-9]+ at 0:01"
expect "gap attack: the run ends, 14 of [0-9]+"
expect "scores: arcade results: GAP ATTACK  NY CITY \| 4,250   14 OF [0-9]+ GAPS \| #1 \| initials entry"
expect "options: arcade: status 0x48"
expect "scores: recorded gaps NY City 4250 \(14 gaps, the last at 0:01"
expect "'UST'"
if [ "$(grep -c "gap attack: the run starts" "$run")" = 2 ] && [ "$(grep -c "gap attack: 14 of" "$run")" = 2 ]; then echo "ok   RETRY starts from 0"; else echo "FAIL RETRY"; fail=1; fi
scores="build/play/qs/$name/highscores.tsv"
if [ "$(grep -cP "\tgaps\t3\t.*\t4250\t1[0-9]{3}\t\t\t14" "$scores")" = 2 ]; then echo "ok   two lines written, the points, the time and the count"; else echo "FAIL the score file"; cat "$scores"; fail=1; fi
if grep -qP "\t(single|career|combo)\t" "$scores"; then echo "FAIL a line on another board"; fail=1; else echo "ok   on no other board"; fi
expect "scores: arcade TO BEAT for mode 5, level 3"
if grep -oE "\bpoints=[0-9]+" "build/play/qs/$name/stats.tsv" | grep -qv "points=0"; then echo "FAIL the stats took the count for points"; fail=1; else echo "ok   no points in the stats"; fi
order=$(grep -oE "options: arcade: status 0x(44|48|e)," "$run" | uniq | tr '\n' ' ')
if echo "$order" | grep -q "status 0x44, options: arcade: status 0x48, options: arcade: status 0xe,"; then echo "ok   results, the gaps, the end menu"; else echo "FAIL the order: $order"; fail=1; fi
rm -f "build/play/qs/$name"/*.otvh
grep -E "CRASH|FATAL|ASSERT" "$run" && fail=1
exit $fail
