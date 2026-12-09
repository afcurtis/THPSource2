"""A headless quick start: python scripts/play/qs/run.py NAME LEVEL MODE DELIVERIES [poll:key:hold ...] [VAR=value ...]

MODE: free, single, speedrun, competition. Keys: enter, esc, down, up, ... (tony/session_scenarios.py KEYS) at an input poll. Writes build/play/qs/NAME/run.txt and
prints the challenge:, options: quick start, scores: lines and the stop."""

import os
import sys
from pathlib import Path

os.makedirs(os.path.expanduser("~/THPSource2/build/play/qs"), exist_ok=True)  # outputs stay in build/

sys.path.insert(0, os.path.expanduser("~/THPSource2"))
from tony import standalone_boot as sb
from tony import standalone_warehouse as sw

sb.set_arch(os.environ.get("OT_ARCH", "64"))   # the x86-64 build players run; OT_ARCH=32 for the 32-bit one

name, level, mode, deliveries = sys.argv[1], int(sys.argv[2]), sys.argv[3], int(sys.argv[4])
keys, extra = [], {}
for arg in sys.argv[5:]:
    if "=" in arg:
        k, v = arg.split("=", 1)
        extra[k] = v
    else:
        poll, key, hold = arg.split(":")
        keys.append({"poll": int(poll), "key": key, "hold": int(hold)})
out = Path(os.path.expanduser("~/THPSource2") + "/build/play/qs") / name
out.mkdir(parents=True, exist_ok=True)
scores = out / "highscores.tsv"
scores.unlink(missing_ok=True)
env = {"OT_QUICK_START": f"{level},0", "OT_QUICK_MODE": "" if mode == "free" else mode, "OT_SCORES_FILE": sw._wine_z_path(scores),
       "OT_INITIALS": "TST"}
env.update(extra)
document = {"name": name, "deliveries": deliveries, "every": 2, "keys": keys, "masks": []}
finished, text = sb.run_standalone(f"qs-{name}", document, extra=env)
(out / "run.txt").write_text(text)
for line in text.splitlines():
    if line.startswith(("challenge:", "scores:", "CRASH")) or "quick start" in line or "FATAL" in line or "session:" in line:
        print(line[:300])
print(f"finished={finished} stop={sw.fatal_line(text)[:300]}")
if scores.exists():
    print(scores.read_text())
