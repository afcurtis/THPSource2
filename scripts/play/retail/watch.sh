#!/bin/bash
mkdir -p "$HOME/THPSource2/build/play/retail"  # outputs stay in build/ (scripts/play/README.md)
# watch.sh LABEL SESSION DELIVERIES ADDR:BYTES,...   retail session run with the session watch on those addresses
cd ~/THPSource2 && source .tools/venv/bin/activate
python scripts/play/retail/watch.py "$@" > build/play/retail/rw_$1.log 2>&1
echo "rc=$?" >> build/play/retail/rw_$1.log
