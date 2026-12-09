#!/bin/bash
# A player's Quick Start run replayed headless at Night, frames as PNGs (scripts/play/replay/shots.py with the run's own camera, free look and trick settings).
#   bash scripts/play/replay/run_folder.sh RUN_FOLDER TAG POLLS FRAMES [VAR=value ...]
#   e.g. run_folder.sh /mnt/c/.../Logs/runs/2026-12-03_15-08-45_NORMAL-QUIT wh 2000 1500,1800 OT_PIXEL_PROBE="253,150" OT_PIXEL_PROBE_FRAMES=1800-1800
# -> build/play/replay/shots/TAG/frame_NNNNN.png and output.txt. The level, skater, look and tricks are read from the run's build.txt; OT_ATMOSPHERE is hour=23.5 unless given.
# A replay drifts from the person's run (the score differs) but usually passes the same places: shoot every 100 frames first and pick the one that matches the screenshot.
set -e
cd "$(dirname "$0")/../../.."
run=$1; tag=$2; polls=$3; frames=$4; shift 4
script=build/play/replay/replay_$tag.txt
mkdir -p build/play/replay
.tools/venv/bin/python scripts/input_log_to_script.py "$run/input.txt" -o "$script" > /dev/null
vars=()
for name in OT_QUICK_START OT_QUICK_LOOK OT_QUICK_TRICKS OT_CAMERA OT_FREELOOK OT_FREELOOK_STICK OT_FREELOOK_SENS OT_PAD_STICK OT_AUTOKICK OT_RETAIL_FIXES OT_FRAME_RATE; do
    value=$(grep -a "^  $name=" "$run/build.txt" | head -1 | sed "s/^  $name=//" | tr -d '\r')
    [ -n "$value" ] && vars+=("$name=$value")
done
level=$(grep -a '^  OT_QUICK_START=' "$run/build.txt" | sed 's/^  OT_QUICK_START=//; s/,.*//' | tr -d '\r')
.tools/venv/bin/python scripts/play/replay/shots.py "$script" "$tag" "$level" "$polls" "$frames" "${vars[@]}" OT_ATMOSPHERE=hour=23.5 "$@"
