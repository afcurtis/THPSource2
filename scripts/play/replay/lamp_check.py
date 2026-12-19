"""enhancedlights.md: a level's lamp table (OT_LAMP_DUMP) against the lamps the draws discovered (OT_LAMP_TRACE) in the same run.

python scripts/play/replay/lamp_check.py DUMP.tsv OUTPUT.txt
  -> lit faces, lamps, discovered lamps on a lit face (within 140 of its extent), the ones that are not (with their texture key and height),
     and the table's lamps with no discovered lamp within 600
"""
import collections
import math
import re
import sys
from pathlib import Path

dump, output = Path(sys.argv[1]), Path(sys.argv[2])
rows = [line.rstrip("\n").split("\t") for line in dump.read_text().splitlines()]
lit = [r for r in rows if r[0] == "face"]
lamps = [[float(v) for v in r[3:6]] for r in rows if r[0] == "lamp"]
text = output.read_text(errors="replace")
found = [([float(v) for v in m.group(1, 2, 3)], m.group(4)) for m in re.finditer(r"confirmed (\S+) (\S+) (\S+) reach \S+ key (\S+)", text)]


def on_lit(point):
    return min((math.dist(point, [float(v) for v in r[6:9]]) - float(r[12]) for r in lit), default=1e9) < 140


missed = collections.Counter((key, round(point[1])) for point, key in found if not on_lit(point))
never = sum(1 for lamp in lamps if not any(math.dist(lamp, point) < 600 for point, _ in found))
print(f"{len(lit)} lit faces, {len(lamps)} lamps; discovered {len(found)}, on a lit face {len(found) - sum(missed.values())}; table lamps never discovered: {never}")
for (key, height), count in sorted(missed.items()):
    print(f"  not on a lit face: key {key} at height {height}: {count}")
