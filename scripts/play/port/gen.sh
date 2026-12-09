#!/bin/bash
mkdir -p "$HOME/THPSource2/build/play/port"  # outputs stay in build/ (scripts/play/README.md)
# regenerate the standalone rows and the hook/Kit tables, then build the hook DLLs (log in build/play/port/build.log)
cd ~/THPSource2
.tools/venv/bin/python scripts/standalone_rows.py > build/play/port/gen.log 2>&1
echo "standalone_rows exit $?" >> build/play/port/gen.log
./tony.sh hooks generate >> build/play/port/gen.log 2>&1
echo "hooks generate exit $?" >> build/play/port/gen.log
git status --short re/config src/hooks >> build/play/port/gen.log
./tony.sh hooks build > build/play/port/build.log 2>&1
tail -5 build/play/port/build.log >> build/play/port/gen.log
grep -n "error" build/play/port/build.log | head -20 >> build/play/port/gen.log
cat build/play/port/gen.log
