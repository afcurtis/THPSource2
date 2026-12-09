"""to_yml.py SEED...: build/play/fuzz/sSEED/scenario.txt -> re/scenarios/hangar-fuzzSEED.yml (an untracked file: remove it after the run, the scenario tests want only the gated ones)."""
import os
import sys
from pathlib import Path

os.makedirs(os.path.expanduser("~/THPSource2/build/play/fuzz"), exist_ok=True)  # outputs stay in build/

sys.path.insert(0, os.path.expanduser("~/THPSource2"))
from tony import capture

names = {v: k for k, v in capture.ACTION_MASKS.items()}
for seed in sys.argv[1:]:
    lines = Path(os.path.expanduser(f"~/THPSource2/build/play/fuzz/s{seed}/scenario.txt")).read_text().splitlines()
    frames = int(next(l for l in lines if l.startswith("frames")).split()[1])
    events = []
    for l in lines:
        if l.startswith("action"):
            _, mask, start, hold = l.split()
            events.append((int(start), names[int(mask, 16)], "press"))
            events.append((int(start) + int(hold), names[int(mask, 16)], "release"))
    events.sort(key=lambda e: (e[0], e[2] != "release"))
    out = ["version: 1", "level: hangar", f"frames: {frames}", "", "input:"]
    for frame, action, state in events:
        out += [f"  - frame: {frame}", f"    action: {action}", f"    state: {state}"]
    out += ["", "forensics:", "  - all", "", "expect:", "  retail: match", ""]
    Path(os.path.expanduser(f"~/THPSource2/re/scenarios/hangar-fuzz{seed}.yml")).write_text("\n".join(out))
    print(seed, len(events), "events")
