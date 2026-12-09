#!/usr/bin/env bash
# A single session that waits on its rules screen (OT_QUICK_WAIT), PLAY, then pause > End Run > Statistics > the end menu's Level Select > the same level:
# the rules screen after a level select, held, from about frame 1500 (16:9, sunset). bash scripts/play/qs/level_select.sh NAME [LEVEL] [VAR=value ...]
# Frames in build/play/qs/NAME (qs/shots.py). The keys are by poll: the waiting screen polls many times a frame, so they are spaced for the first wait to take them.
name=$1; level=${2:-4}; shift 2 2>/dev/null || shift $#
cd ~/THPSource2 || exit 1
K="2000:enter:4 2300:esc:4 2340:down:4 2380:down:4 2420:down:4 2460:enter:4 2550:enter:4 2700:down:4 2740:enter:4 2800:enter:4"
.tools/venv/bin/python scripts/play/qs/shots.py "$name" "$level" single 7000 1000:7000:250 $K OT_QUICK_WAIT=1 OT_ASPECT=16:9 OT_ATMOSPHERE=hour=19.5 OT_UNLOCK=levels,skaters "$@"
