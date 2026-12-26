#!/usr/bin/env bash
# Arcade Mode's Settings headless (plans ArcadeMode.md, A4; deck and trucks 2026-12-18): bash scripts/play/qs/arcade_settings.sh [NAME]
# OT_ARCADE=1 with a scratch THPSource2.ini (OPENTONY_SETTINGS) that has the launcher's deck, trucks and moves (Bob's second deck, Stencil Enforcer, on Tight; THPS3's
# moves): SETTINGS -> down past RIDE, skater right (Tony Hawk -> Bob Burnquist), style right (B), time left (Real Time -> Fast Cycle: live), weather left (Clear -> Snowy: live), APPLY (the
# file written, the home reloads with Bob on that deck), Esc -> FREE SKATE -> NY City. Checks the log and the file's keys (the launcher's own and the other lines kept).
# Output: build/play/qs/NAME/run.txt, build/play/qs/NAME/THPSource2.ini
set -u
cd "$(dirname "$0")/../../.."
name="${1:-arcade-settings}"
out="build/play/qs/$name"
mkdir -p "$out"
ini="$out/THPSource2.ini"
printf '; kept\r\n[Game]\r\nAutokick=1\r\nQuickSkater=0\r\nQuickLook=0\r\nMoves=thps3\r\n[Arcade]\r\nDecks=0,1\r\nTrucks=1,0\r\n[Atmosphere]\r\nTimeOfDay=3\r\nWeather=2\r\nDayLength=8\r\n[Other]\r\nX=1\r\n' > "$ini"
wine_ini=$(.tools/venv/bin/python -c "import sys; sys.path.insert(0,'.'); from tony import standalone_warehouse as sw; print(sw._wine_z_path(__import__('pathlib').Path('$ini').resolve()))")
# side by side: a new skater left with Back alone (2026-12-26): written, the home reloaded with it, the main menu on SETTINGS
back_ini="$out/back.ini"
printf '[Game]\r\nQuickSkater=0\r\nQuickLook=0\r\n' > "$back_ini"
timeout 1800 .tools/venv/bin/python scripts/play/qs/run.py "$name-back" 3 free 3400 \
    600:up:2 630:up:2 660:up:2 750:enter:2 775:down:2 800:right:2 900:esc:2 OT_ARCADE=1 "OPENTONY_SETTINGS=${wine_ini%THPSource2.ini}back.ini" >/dev/null 2>&1 &
timeout 1800 .tools/venv/bin/python scripts/play/qs/run.py "$name" 3 free 5000 \
    600:down:2 630:down:2 660:down:2 690:down:2 720:down:2 750:enter:2 775:down:2 \
    800:right:2 830:down:2 860:right:2 890:down:2 920:left:2 950:down:2 980:left:2 1010:down:2 \
    1220:enter:2 \
    2200:esc:2 2260:up:2 2320:enter:2 2400:enter:2 OT_ARCADE=1 "OPENTONY_SETTINGS=$wine_ini" >/dev/null 2>&1
wait
run="$out/run.txt"
back_run="build/play/qs/$name-back/run.txt"
fail=0
expect() {
    if grep -q -- "$1" "$2"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi
}
expect "options: arcade: status 0x43" "$run"
expect "options: arcade: settings written (skater 1, look 1, deck 1, trucks 0, time 5, weather 3)" "$run"
expect "options: arcade: skater 0 rides deck 0 (Full Skull 99), Medium trucks" "$run"
expect "options: arcade: skater 1 rides deck 1 (Stencil Enforcer), Tight trucks" "$run"
expect "options: quick start: free skate, level 3, skater 1, look 1" "$run"
expect "options: arcade: skater bonus 20 20 20 20 20, trucks 1" "$run"   # every deck owned: the last deck's 5/5/5 (init_stats)
expect "options: arcade: skater bonus 20 20 20 20 20, trucks 0" "$run"   # Tight, after APPLY
expect "options: arcade: pick: skater 1, look 1, deck 1, trucks 0, time 5, weather 3$" "$run"
expect "QuickSkater=1" "$ini"
expect "QuickLook=1" "$ini"
expect "\[Arcade\]" "$ini"
expect "^TimeOfDay=5" "$ini"
expect "^Weather=3" "$ini"
expect "^Decks=0,1.$" "$ini"
expect "^Trucks=1,0.$" "$ini"
expect "^TimeOfDay=3" "$ini"   # the launcher's [Atmosphere] (Career's), untouched
expect "^Weather=2" "$ini"
expect "^Moves=thps3" "$ini"
expect "moves: thps3 (manual,revert" "$run"
expect "; kept" "$ini"
expect "Autokick=1" "$ini"
expect "DayLength=8" "$ini"
expect "options: arcade: settings written (skater 1, look 0" "$back_run"
expect "options: quick start: free skate, level 3, skater 1, look 0" "$back_run"
expect "QuickSkater=1" "$back_ini"
last=$(grep -o "options: arcade: menu 0x4[0-9] on [A-Z ]*" "$back_run" | tail -1)
if [ "$last" = "options: arcade: menu 0x41 on SETTINGS" ]; then echo "ok   Back with a new skater: home on SETTINGS"; else echo "FAIL Back with a new skater: $last"; fail=1; fi
exit $fail
