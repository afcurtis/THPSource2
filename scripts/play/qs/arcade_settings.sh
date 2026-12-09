#!/usr/bin/env bash
# Arcade Mode's Settings headless (plans ArcadeMode.md, A4): bash scripts/play/qs/arcade_settings.sh [NAME]
# OT_ARCADE=1 with a scratch THPSource2.ini (OPENTONY_SETTINGS): SETTINGS -> skater right (Bob Burnquist), style right (B), time right (Dawn), weather right (Overcast),
# Esc (the file written) -> FREE SKATE -> NY City, the level on screen: the values changed, so it loads again with them (no play-on). Checks the log and the file's keys
# (its other lines kept). Output: build/play/qs/NAME/run.txt, build/play/qs/NAME/THPSource2.ini
set -u
cd "$(dirname "$0")/../../.."
name="${1:-arcade-settings}"
out="build/play/qs/$name"
mkdir -p "$out"
ini="$out/THPSource2.ini"
printf '; kept\r\n[Game]\r\nAutokick=1\r\nQuickSkater=0\r\nQuickLook=0\r\n[Atmosphere]\r\nTimeOfDay=0\r\nWeather=0\r\nDayLength=8\r\n[Other]\r\nX=1\r\n' > "$ini"
wine_ini=$(.tools/venv/bin/python -c "import sys; sys.path.insert(0,'.'); from tony import standalone_warehouse as sw; print(sw._wine_z_path(__import__('pathlib').Path('$ini').resolve()))")
timeout 1800 .tools/venv/bin/python scripts/play/qs/run.py "$name" 3 free 3400 \
    600:down:2 630:down:2 660:down:2 690:down:2 750:enter:2 800:right:2 850:down:2 880:right:2 910:down:2 940:right:2 970:down:2 1000:right:2 1050:esc:2 \
    1100:up:2 1130:up:2 1160:up:2 1190:up:2 1250:enter:2 1300:enter:2 OT_ARCADE=1 "OPENTONY_SETTINGS=$wine_ini" >/dev/null 2>&1
run="$out/run.txt"
fail=0
expect() {
    if grep -q -- "$1" "$2"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi
}
expect "options: arcade: status 0x43" "$run"
expect "options: arcade: settings written (skater 1, look 1, time 1, weather 1)" "$run"
expect "options: arcade: pick: skater 1, look 1, time 1, weather 1 (load)" "$run"
expect "options: quick start: free skate, level 3, skater 1, look 1" "$run"
expect "QuickSkater=1" "$ini"
expect "QuickLook=1" "$ini"
expect "TimeOfDay=1" "$ini"
expect "Weather=1" "$ini"
expect "; kept" "$ini"
expect "Autokick=1" "$ini"
expect "DayLength=8" "$ini"
exit $fail
