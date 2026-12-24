"""Split Screen on THPS1's levels (plans thps1.md T4), headless in the 64-bit standalone: a one-minute Trick Attack on each THPS1 row given (0..8), as the
launcher starts it (OT_LEVEL_SET=thps1, OT_QUICK_START=row). Prints the level set and split: lines and the round line (level 14 + row); frames in
build/play/qs/thps1-split-ROW/.

    .tools/venv/bin/python scripts/play/thps1/split.py ROW [ROW ...] [VAR=value ...]

OT_IMPORT_DIR=Z:<import> OT_PARK_UNLIMITED=1: on the Dreamcast disc's files.
"""
from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
PY = str(ROOT / ".tools/venv/bin/python")


def main() -> int:
    out = ROOT / "build/play/thps1/split"
    out.mkdir(parents=True, exist_ok=True)
    for row in (a for a in sys.argv[1:] if "=" not in a):
        rounds = out / f"rounds-{row}.txt"
        rounds.unlink(missing_ok=True)
        cmd = [PY, str(ROOT / "scripts/play/qs/shots.py"), f"thps1-split-{row}", row, "free", "5200", "900", "OT_LEVEL_SET=thps1",
               "OT_SPLIT_SCREEN=mode=5,layout=side,p2=4:0,hcap=0:0,time=1", "OT_P1_INPUT=keyboard", "OT_P2_INPUT=pad2", f"OT_SPLIT_RESULT={rounds}", *(a for a in sys.argv[1:] if "=" in a)]
        subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=1500, check=False)
        text = (ROOT / "build/play/qs" / f"thps1-split-{row}" / "run.txt").read_text(errors="replace")
        print(f"== row {row}")
        for line in text.splitlines():
            if re.match(r"level set|split: (round|two-player)|options: THPS1|game: ASSERT|CRASH|FATAL", line):
                print(line[:200])
        print(rounds.read_text() if rounds.exists() else "(no round)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
