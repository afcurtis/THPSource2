#!/usr/bin/env bash
# Arcade Mode's in-game PROGRESS headless (one page a skater since 2026-12-23): bash scripts/play/qs/arcade_boards.sh [NAME [VAR=value ...]]
# A score folder of its own: Tony Hawk's career with 6 goals on NY City, a gold on Skatestreet, Warehouse whole and a silver on Skatepark Chicago; THPS4's with 5
# goals of College. OT_ARCADE=1 boots the home; Down to PROGRESS, Enter opens the page on Tony Hawk; Right: Bob Burnquist; Left twice: past
# Tony Hawk to the last skater; Esc: the main menu. THPS3 and THPS4 have a row with an import that has their goals (OT_IMPORT_DIR, default build/thps4-import).
# Output: build/play/qs/NAME/run.txt, frame_*.png (pages at about 960 to 1260)
set -u
cd "$(dirname "$0")/../../.."
name="${1:-arcade-boards}"
[ $# -gt 0 ] && shift
wine() { local path="$PWD/$1"; echo "Z:${path//\//\\}"; }
data="build/play/qs/${name}-data"
mkdir -p "$data"
rm -f "$data"/*.tsv
printf '# THPSource2 arcade career v2\nskater\tlevel\tgoals\tcash0\tcash1\n0\t3\t63\t0\t0\n0\t5\t1024\t0\t0\n0\t14\t63\t0\t0\n0\t17\t2048\t0\t0\n' > "$data/arcade_career.tsv"
printf '# THPSource2 arcade career THPS4 v1\nskater\tlevel\tbought\tpaid\tgoals\titems\n0\t0\t0\t0\t31\t0\n' > "$data/arcade_career4.tsv"
# two of The Hangar's gaps and one of Chopper Drop's (no career level) by Tony; one with a cheat on, which does not count
{
    printf '# THPSource2 stats v1\nvisit\t1\t2026-12-24 10:00:00\tfree\t0\tThe Hangar\t0\tTony Hawk\t0\t60\nrecord\t1\tgap\t2\t[CHOPPER HOP]\nrecord\t1\tgap\t1\t[FLYIN HIGH]\n'
    printf 'visit\t2\t2026-12-24 10:10:00\tsingle\t8\tChopper Drop\t0\tTony Hawk\t0\t60\nrecord\t2\tgap\t1\t[1 POTATO]\n'
    printf 'visit\t3\t2026-12-24 10:20:00\tsingle\t0\tThe Hangar\t0\tTony Hawk\t1\t60\nrecord\t3\tgap\t1\t[HIGH STEPPIN]\n'
} > "$data/stats.tsv"
cp "$data/arcade_career.tsv" "$data/before.txt"
timeout 2400 .tools/venv/bin/python scripts/play/qs/shots.py "$name" 3 free 2900 880:1300:20 \
    750:down:2 770:down:2 790:down:2 810:down:2 830:down:2 850:down:2 875:enter:2 980:right:2 1080:left:2 1140:left:2 1240:esc:2 \
    OT_ARCADE=1 "OT_SCORES_FILE=$(wine "$data/highscores.tsv")" "OT_STATS_FILE=$(wine "$data/stats.tsv")" "OT_IMPORT_DIR=$(wine build/thps4-import)" "$@" >/dev/null 2>&1
run="build/play/qs/$name/run.txt"
fail=0
expect() {
    if grep -qE -- "$1" "$run"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi
}
expect "options: arcade: status 0x46"
expect "progress: skater 0 Tony Hawk \| THPS1 6/36 0/3 0/[0-9]+ \| THPS2 6/50 1/3 3/[0-9]+ \| THPS3 0/50 0/3 0/[1-9][0-9]+ \| THPS4 5/[0-9]+ 0/[0-9]+ 0/[0-9]+ \| [0-9]+%"
expect "progress: skater 1 Bob Burnquist \| THPS1 0/36 0/3 0/[0-9]+ \| THPS2 0/50 0/3 0/[0-9]+ \| THPS3 0/50 0/3 0/[0-9]+ \| THPS4 0/[0-9]+ 0/[0-9]+ 0/[0-9]+ \| 0%"
pages=$(grep -c "progress: skater" "$run")
if [ "$pages" = 4 ]; then echo "ok   four pages: right, left, left past the first"; else echo "FAIL $pages pages, not 4"; fail=1; fi
if grep -q "options: arcade: status 0x45" "$run"; then echo "FAIL the old submenu"; fail=1; else echo "ok   no submenu"; fi
last=$(grep "options: arcade: status" "$run" | tail -1)
if echo "$last" | grep -q "status 0x41"; then echo "ok   back to the main menu"; else echo "FAIL back to the main menu ($last)"; fail=1; fi
if grep -v "^# cheats checked" "$data/arcade_career.tsv" | cmp -s - "$data/before.txt"; then echo "ok   the career file as it was"; else echo "FAIL the career file changed"; fail=1; fi
grep -E "CRASH|FATAL|ASSERT" "$run" && fail=1
exit $fail
