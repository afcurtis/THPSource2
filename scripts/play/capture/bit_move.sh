#!/bin/bash
mkdir -p "$HOME/THPSource2/build/play/capture"  # outputs stay in build/ (scripts/play/README.md)
# bit_move.sh NAME CASES SEED: forced calls of CGLineBit_Move (group bit5) and the bit-calls fixture (no build, no replay)
cd ~/THPSource2
bash scripts/play/capture/forced_calls.sh bit5 40b1d0 "${2:-500}" "${3:-91}" build/play/capture/$1.ndjson > build/play/capture/$1.log 2>&1
tail -1 build/play/capture/$1.log
source .tools/venv/bin/activate
python scripts/make_career_calls_fixture.py build/play/capture/$1.ndjson re/evidence/fixtures/bit-calls-$1.txt --title "Retail forced calls (10g s24): CGLineBit_Move" --curated | head -3
echo CAP24CDONE
