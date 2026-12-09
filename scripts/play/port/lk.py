"""lk.py ADDR...: the DLL symbol before each address and the offset into it, from build/play/port/nm2.txt (port/lk.sh writes it)."""
import bisect
import sys
from pathlib import Path

rows = []
for line in Path("build/play/port/nm2.txt").read_text(errors="replace").splitlines():
    parts = line.split(None, 2)
    if len(parts) == 3:
        try:
            rows.append((int(parts[0], 16), parts[2].strip()))
        except ValueError:
            continue
rows.sort()
keys = [row[0] for row in rows]
for text in sys.argv[1:]:
    value = int(text, 16)
    index = bisect.bisect_right(keys, value) - 1
    print(text, rows[index][1][:200], hex(value - rows[index][0]))
