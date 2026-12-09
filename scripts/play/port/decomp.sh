#!/bin/bash
mkdir -p "$HOME/THPSource2/build/play/port"  # outputs stay in build/ (scripts/play/README.md)
# decompile the given addresses into build/play/port/ADDR.c
cd ~/THPSource2
for a in "$@"; do
    ./tony.sh ghidra decompile "$a" > "build/play/port/$a.c" 2>&1
    echo "$a $(wc -l < "build/play/port/$a.c")"
done
