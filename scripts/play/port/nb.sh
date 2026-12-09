#!/bin/bash
mkdir -p "$HOME/THPSource2/build/play/port"  # outputs stay in build/ (scripts/play/README.md)
# native build of the given targets (default: the runtime library); log in build/play/port/nb.log
cd ~/THPSource2
t="${@:-opentony_runtime}"
cmake -S . -B build/native > build/play/port/nb.log 2>&1
cmake --build build/native -j16 --target $t >> build/play/port/nb.log 2>&1
echo "exit $?" >> build/play/port/nb.log
grep -E "error|warning: " build/play/port/nb.log | head -30
tail -1 build/play/port/nb.log