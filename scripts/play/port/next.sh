#!/bin/bash
mkdir -p "$HOME/THPSource2/build/play/port"  # outputs stay in build/ (scripts/play/README.md)
# generate rows and adapters, build the DLLs, run the standalone career for N seconds and name the next stop: next.sh [SESSION] [SECONDS]
cd ~/THPSource2
bash scripts/play/port/gen.sh > build/play/port/gen_out.txt 2>&1
echo "gen exit: $(grep -c . build/play/port/gen_out.txt) lines; errors:"
grep -n "error" build/play/port/gen_out.txt | head -10
bash scripts/play/port/respin.sh "${1:-boot-career-hangar}" "${2:-200}"
