#!/usr/bin/env python3
"""mutate.py SRC FIXTURE[,FIXTURE...] MUTANTS.py [ONLY_PREFIX]: replay the skater test over single-edit mutants of SRC.

MUTANTS.py defines MUTANTS = [(name, from, to), ...]. A mutant survives when the replay still reports 0 mismatches. SRC is restored at the end (also on error).
"""
import re
import runpy
import subprocess
import sys
from pathlib import Path

root = (__import__("os").path.expanduser("~/THPSource2") + "/")
src, fixtures, mutants_file = sys.argv[1], sys.argv[2].split(","), sys.argv[3]
only = sys.argv[4] if len(sys.argv) > 4 else ""
mutants = runpy.run_path(mutants_file)["MUTANTS"]
path = root + src
original = Path(path).read_text()
test = root + "build/native/opentony_skater_retail_calls_test"


def build():
    subprocess.run(["bash", root + "scripts/play/port/nb.sh", "opentony_skater_retail_calls_test"], cwd=root, capture_output=True, check=False)


def replay():
    out = subprocess.run([test] + [root + f for f in fixtures], cwd=root, capture_output=True, text=True, check=False)
    text = out.stdout + out.stderr
    m = re.search(r"(\d+) cases replayed, (\d+) mismatches", text)
    return (int(m.group(1)), int(m.group(2))) if m else (0, -1)


try:
    for name, a, b in mutants:
        if only and not name.startswith(only):
            continue
        if a not in original:
            print(f"{name}: PATTERN NOT FOUND", flush=True)
            continue
        Path(path).write_text(original.replace(a, b, 1))
        build()
        cases, bad = replay()
        flag = "SURVIVED" if bad == 0 else ("build/run error" if bad < 0 else "")
        print(f"{name}: {cases} cases, {bad} mismatches {flag}", flush=True)
finally:
    Path(path).write_text(original)
    build()
    print(f"restored; baseline: {replay()}", flush=True)
