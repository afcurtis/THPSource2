#!/bin/bash
mkdir -p "$HOME/THPSource2/build/play/port"  # outputs stay in build/ (scripts/play/README.md)
# resolver_watch.sh DELIVERIES ADDRS: the standalone Warehouse idle run with OT_RESOLVER_WATCH=ADDRS; the watch lines summarised (call, native, count) and the last few
cd ~/THPSource2
.tools/venv/bin/python scripts/play/port/standalone_watch.py warehouse-idle "$1" watch "OT_RESOLVER_WATCH=$2" > build/play/port/w22.txt 2>&1
grep -c watch build/play/port/w22.txt
grep watch build/play/port/w22.txt | sed -E 's/\(.*\)//; s/\[poll [0-9]+\]//' | sort | uniq -c | head -20
grep watch build/play/port/w22.txt | tail -${3:-4}
