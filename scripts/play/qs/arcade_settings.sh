#!/usr/bin/env bash
# Arcade Mode's Settings headless (plans ArcadeMode.md, A4): bash scripts/play/qs/arcade_settings.sh [NAME]
# OT_ARCADE=1 with a scratch THPSource2.ini (OPENTONY_SETTINGS): SETTINGS -> skater right (Bob Burnquist: the home reloads with him, Settings back on SKATER),
# style right (B: reloads again, back on STYLE), time left (Real Time, the default with no [Arcade] keys, -> Fast Cycle: live), weather right (Overcast: live),
# Esc (the file written) -> FREE SKATE -> NY City, the level on screen with these values: plays on (no load). Checks the log and the file's keys (the launcher's
# [Atmosphere] and the other lines kept). Output: build/play/qs/NAME/run.txt, build/play/qs/NAME/THPSource2.ini
set -u
cd "$(dirname "$0")/../../.."
name="${1:-arcade-settings}"
out="build/play/qs/$name"
mkdir -p "$out"
ini="$out/THPSource2.ini"
printf '; kept\r\n[Game]\r\nAutokick=1\r\nQuickSkater=0\r\nQuickLook=0\r\n[Atmosphere]\r\nTimeOfDay=3\r\nWeather=2\r\nDayLength=8\r\n[Other]\r\nX=1\r\n' > "$ini"
wine_ini=$(.tools/venv/bin/python -c "import sys; sys.path.insert(0,'.'); from tony import standalone_warehouse as sw; print(sw._wine_z_path(__import__('pathlib').Path('$ini').resolve()))")
timeout 1800 .tools/venv/bin/python scripts/play/qs/run.py "$name" 3 free 7000 \
    600:down:2 630:down:2 660:down:2 690:down:2 720:down:2 750:enter:2 800:right:2 \
    1400:down:2 1430:right:2 \
    2600:down:2 2630:left:2 2660:down:2 2690:right:2 2750:esc:2 \
    2800:up:2 2830:up:2 2860:up:2 2950:enter:2 3000:enter:2 OT_ARCADE=1 "OPENTONY_SETTINGS=$wine_ini" >/dev/null 2>&1
run="$out/run.txt"
fail=0
expect() {
    if grep -q -- "$1" "$2"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi
}
expect "options: arcade: status 0x43" "$run"
expect "options: arcade: settings written (skater 1, look 0, time 6, weather 0)" "$run"
expect "options: quick start: free skate, level 3, skater 1, look 0" "$run"
expect "options: quick start: free skate, level 3, skater 1, look 1" "$run"
expect "options: arcade: settings written (skater 1, look 1, time 5, weather 1)" "$run"
expect "options: arcade: pick: skater 1, look 1, time 5, weather 1$" "$run"
expect "QuickSkater=1" "$ini"
expect "QuickLook=1" "$ini"
expect "\[Arcade\]" "$ini"
expect "^TimeOfDay=5" "$ini"
expect "^Weather=1" "$ini"
expect "^TimeOfDay=3" "$ini"   # the launcher's [Atmosphere] (Career's), untouched
expect "^Weather=2" "$ini"
expect "; kept" "$ini"
expect "Autokick=1" "$ini"
expect "DayLength=8" "$ini"
exit $fail
