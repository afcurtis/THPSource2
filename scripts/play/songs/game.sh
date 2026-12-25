#!/bin/bash
# game.sh NAME DIRS SHOTS DELIVERIES [VAR=value ...]: a headless Hangar quick start with the custom soundtrack from DIRS (folders of build/play/songs, '|' between them), on SDL's dummy sound device,
# with the songs' names up. Prints the music lines; pictures and run.txt in build/play/qs/NAME. The game files are the test install's (OT_TEST_INSTALL)
cd "$(dirname "$0")/../../.."
win() { echo "Z:$1" | tr / '\\'; }
IFS='|' read -ra list <<< "$2"; dirs=""
for d in "${list[@]}"; do dirs="$dirs${dirs:+|}$(win "$PWD/build/play/songs/$d")"; done
.tools/venv/bin/python scripts/play/qs/shots.py "$1" 0 free "$4" "$3" OT_CUSTOM_MUSIC=1 "OT_MUSIC_DIR=$(win "$PWD/build/play/songs/none")" "OT_MUSIC_DIRS=$dirs" OT_MUSIC_NOW_PLAYING=1 \
    OT_MOVIE_LOG=1 OPENTONY_PLAY_MUSIC=1 OT_PACING=realtime OT_MUSIC_LEVEL=5 OT_AUDIO=dummy "OPENTONY_MEDIA_DIR=$(win "${OT_TEST_INSTALL:?set OT_TEST_INSTALL}/Data/Game")\\" "OPENTONY_FFMPEG_DIR=$(win "$PWD/.tools/ffmpeg/x86_64/bin")\\" "${@:5}" | tail -1
grep 'music:\|StartBink\|movie: start\|opened\|FATAL\|CRASH' "build/play/qs/$1/run.txt" | head -60
