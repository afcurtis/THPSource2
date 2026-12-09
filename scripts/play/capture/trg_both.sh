#!/usr/bin/env bash
mkdir -p "$HOME/THPSource2/build/play/capture"  # outputs stay in build/ (scripts/play/README.md)
# trace the interpreter over the Hangar (level 0) and Warehouse (level 12) loads: trg_both.sh [FRAMES]
cd $HOME/THPSource2
frames=${1:-600}
bash scripts/play/wine/kill_probe.sh > /dev/null 2>&1
bash scripts/play/capture/trg.sh build/play/capture/trg_hangar.ndjson 0 4000 40 "$frames"
cp build/play/capture/run_trg.log build/play/capture/run_trg_hangar.log
bash scripts/play/wine/kill_probe.sh > /dev/null 2>&1
bash scripts/play/capture/trg.sh build/play/capture/trg_warehouse.ndjson 12 4000 40 "$frames"
cp build/play/capture/run_trg.log build/play/capture/run_trg_warehouse.log
echo both done > build/play/capture/run_trg_both.done
