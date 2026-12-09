#!/usr/bin/env bash
# run_calls.sh GROUPS CASES OUT: one forced-call capture (re/gdb/probes/frontend_calls.py, the P410_* probe) on a loaded level ($P44_LEVEL, default 12) -> OUT (ndjson).
# Optional settings (P410_TIMEOUT, _FRAME, _SEED, _ONLY, _TRACE, _WATCHDOG) come from build/play/capture/env_calls.sh when it exists: capfn.sh's run() writes it.
# Log build/play/capture/run_calls.log; the exit status in build/play/capture/run_calls.done. Then scripts/make_career_calls_fixture.py OUT FIXTURE --curated.
# Rewritten 2026-12-09 (the original was never tracked); check: forced_calls.sh bit3 405e60 500 91 then make_career_calls_fixture.py reproduces re/evidence/fixtures/bit-calls-wobbly-move.txt byte for byte (80 s).
cd "$HOME/THPSource2" && source .tools/venv/bin/activate
mkdir -p build/play/capture
[ -f build/play/capture/env_calls.sh ] && source build/play/capture/env_calls.sh
export P410_GROUPS="$1" P410_CASES="$2" P410_OUT="$3"
timeout "${P410_TIMEOUT:-3000}" python scripts/play/capture/run_gdb_level.py re/gdb/probes/frontend_calls.py > build/play/capture/run_calls.log 2>&1
echo "rc=$?" > build/play/capture/run_calls.done
