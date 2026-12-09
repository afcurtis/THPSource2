#!/usr/bin/env bash
mkdir -p "$HOME/THPSource2/build/play/capture"  # outputs stay in build/ (scripts/play/README.md)
# Hangar, Warehouse, then levels 1..11: trg_all.sh [FRAMES]
cd $HOME/THPSource2
bash scripts/play/capture/trg_both.sh "${1:-600}"
bash scripts/play/capture/trg_levels.sh 1 11 200
echo all done > build/play/capture/run_all.done
