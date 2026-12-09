#!/usr/bin/env bash
mkdir -p "$HOME/THPSource2/build/play/capture"  # outputs stay in build/ (scripts/play/README.md)
# usage: trg.sh OUT [LEVEL] [MAX_CALLS] [QUOTA] [STOP_FRAMES]   trace TRG_InterpretCommandStream on a level load
cd $HOME/THPSource2 && source .tools/venv/bin/activate
export M10_OUT=${1:-build/play/capture/trg.ndjson}
export P44_LEVEL=${2:-0}
export M10_MAX=${3:-4000}
export M10_QUOTA=${4:-40}
export M10_STOP_FRAMES=${5:-0}
timeout 1200 python scripts/play/capture/run_gdb_level.py scripts/play/capture/trg_trace.py > build/play/capture/run_trg.log 2>&1
echo "done rc=$?" >> build/play/capture/run_trg.log
