#!/bin/bash
mkdir -p "$HOME/THPSource2/build/play/port"  # outputs stay in build/ (scripts/play/README.md)
# build the hook/standalone DLLs, then run the standalone boot of a session for N seconds: respin.sh [NAME] [SECONDS]; prints the FATAL line and the tail of the log
cd ~/THPSource2
./tony.sh hooks build > build/play/port/build.log 2>&1
grep -n "error" build/play/port/build.log | head -10
.tools/venv/bin/python scripts/play/port/spin.py "${1:-boot-career-hangar}" "${2:-200}" OT_FILES_LOG=1 2>&1 | tail -3
grep -n "FATAL" build/play/port/spin.txt | cut -c1-500
tail -n 6 build/play/port/spin.txt | cut -c1-300
