#!/usr/bin/env bash
# Arcade's stats headless (2026-12-18, the launcher's Edit Stats): bash scripts/play/qs/arcade_stats.sh [NAME]
# OT_ARCADE=1 with a scratch THPSource2.ini: Tony Hawk's stats 0..9, his deck bonus off. Boots to Arcade's home and checks the log: the stats written and no
# deck bonus (init_stats' shorts all 0). Output: build/play/qs/NAME/run.txt
set -u
cd "$(dirname "$0")/../../.."
name="${1:-arcade-stats}"
out="build/play/qs/$name"
mkdir -p "$out"
ini="$out/THPSource2.ini"
printf '[Game]\r\nQuickSkater=0\r\nQuickLook=0\r\n[Arcade]\r\nStats=0123456789\r\nDeckPremium=0\r\n' > "$ini"
wine_ini=$(.tools/venv/bin/python -c "import sys; sys.path.insert(0,'.'); from tony import standalone_warehouse as sw; print(sw._wine_z_path(__import__('pathlib').Path('$ini').resolve()))")
timeout 1800 .tools/venv/bin/python scripts/play/qs/run.py "$name" 3 free 1500 OT_ARCADE=1 "OPENTONY_SETTINGS=$wine_ini" >/dev/null 2>&1
run="$out/run.txt"
fail=0
expect() {
    if grep -q -- "$1" "$2"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi
}
expect "options: arcade: stats 0 1 2 3 4 5 6 7 8 9, deck bonus off" "$run"
expect "options: arcade: skater bonus 0 0 0 0 0" "$run"
exit $fail
