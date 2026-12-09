#!/bin/bash
mkdir -p "$HOME/THPSource2/build/play/fuzz"  # outputs stay in build/ (scripts/play/README.md)
# rerun.sh LEVEL SEED [FRAMES]: one plain seed again with the exit code; the output lands where the original did (build/play/fuzz/LNsSEED)
cd ~/THPSource2
.tools/venv/bin/python scripts/play/fuzz/rerun_seed.py "$@" 2>&1 | grep -v 'No-CD\|bogus'
grep -v 'No-CD\|bogus\|^game:\|resolve:' build/play/fuzz/L${1}s${2}/output.txt | tail -5 | cut -c1-240
