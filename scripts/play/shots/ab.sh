#!/usr/bin/env bash
# School II's opening view with the player's graphics, then with one option changed a run: which one makes a cut-out see-through.
#   bash scripts/play/shots/ab.sh [FRAMES] [LEVEL]   -> build/play/qs/stp-<variant>/frame_NNNNN.png
set -u
cd "$(dirname "$0")/../../.."
frames=${1:-300}
level=${2:-1}
data="Z:$(echo "${OT_TEST_INSTALL:-/mnt/c/VSCode/THPS2/THPSource2-test}/Data" | sed 's#/#\\#g')"
base=(OT_PSX_COLOR=1 OT_FOG_DISTANCE=off OT_DETAIL_DISTANCE=max OT_TEXTURE_FILTER=smooth OT_ANISOTROPY=16 OT_MSAA=8 OT_ALPHA_TO_COVERAGE=1
      OT_INTERNAL_RESOLUTION=window OT_SUPERSAMPLE=4 OT_AMBIENT_OCCLUSION=high OT_RETAIL_FIXES=1 "OT_TEXTURE_PACK=$data\\Upscaled|$data\\TrueColour")
run() {
    local name=$1; shift
    .tools/venv/bin/python scripts/play/qs/shots.py "stp-$name" "$level" single 3000 "$frames" "${base[@]}" "$@" | tail -1
}
run fixhaze OT_HAZE=60
run fixdebug OT_HAZE=60 OT_WORLD_DEBUG=distance
run fixnohaze OT_HAZE=
echo DONE
