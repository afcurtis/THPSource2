#!/bin/bash
mkdir -p "$HOME/THPSource2/build/play/fuzz"  # outputs stay in build/ (scripts/play/README.md)
# wide.sh "LEVELS" TAG [FIRST COUNT FRAMES [EXTRA_ENV]]: fuzz_hangar over levels -> build/play/fuzz/wide_TAG.txt
cd ~/THPSource2
rm -f build/play/fuzz/wide_.txt
bash scripts/play/fuzz/levels.sh "$1" "${3:-11}" "${4:-90}" "${5:-600}" "build/play/fuzz/wide_$2.txt"
