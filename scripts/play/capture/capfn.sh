#!/usr/bin/env bash
# sourced by the forced-call scripts (forced_calls.sh): run GROUPS CASES OUT [ONLY] [SEED] [TIMEOUT] -> one capture through run_calls.sh, its status on stdout
# Recovered from a 2026-11-10 transcript (untracked until 2026-12-09); paths moved to scripts/play/capture and build/play/capture.
cd "$HOME/THPSource2"
mkdir -p build/play/capture
run() {
  printf 'export P410_TRACE=1\nexport P410_TIMEOUT=%s\nexport P410_FRAME=5\nexport P410_WATCHDOG=60\nexport P410_SEED=%s\n' "${6:-3000}" "${5:-1}" > build/play/capture/env_calls.sh
  [ -n "$4" ] && printf 'export P410_ONLY=%s\n' "$4" >> build/play/capture/env_calls.sh
  bash scripts/play/capture/run_calls.sh "$1" "$2" "$3"
  echo "$3: $(cat build/play/capture/run_calls.done)"
}
