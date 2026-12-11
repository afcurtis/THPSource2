"""The set swap in one run (64-bit standalone, Arcade): New York (THPS2) under the Arcade menu -> FREE SKATE -> row 0 written as THPS1 level A at poll 0 ->
the THPS2 rows put back -> CHANGE LEVEL -> School II (THPS2, row 1) -> row 0 written as THPS1 level B -> CHANGE LEVEL -> row 0 (THPS1 B).

    .tools/venv/bin/python scripts/play/thps1/swap.py [A [B]]      # default A=1 (School), B=7 (Streets)

Watched words: the TRG name pointer 0x0052dd14, the gap table 0x0056dd58, the level 0x0056a898, the level sound bank 0x0053792c, the game mode 0x00561c74.
Frames at each level in build/play/qs/thps1-swap/; the watch lines and a verdict printed.
"""
from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
PY = str(ROOT / ".tools/venv/bin/python")


def rows(*args: str) -> str:
    return subprocess.run([PY, str(ROOT / "scripts/play/thps1/rows.py"), *args], capture_output=True, text=True, check=True).stdout.strip()


def main() -> int:
    a = int(sys.argv[1]) if len(sys.argv) > 1 else 1
    b = int(sys.argv[2]) if len(sys.argv) > 2 else 7
    pokes = ",".join([rows("pokes", str(a), "0", "0"), rows("restore", "0", "1700"), rows("pokes", str(b), "0", "2600")])
    keys = ("780:enter:3 800:up:3 815:up:3 830:up:3 860:enter:3 "            # FREE SKATE -> list (cursor on NY) -> row 0 -> THPS1 A
            "1800:esc:3 1840:down:3 1860:down:3 1880:enter:3 1920:down:3 1950:enter:3 "   # pause -> CHANGE LEVEL -> row 1 (School II)
            "2700:esc:3 2740:down:3 2760:down:3 2780:enter:3 2820:up:3 2850:enter:3").split()  # pause -> CHANGE LEVEL -> row 0 -> THPS1 B
    cmd = [PY, str(ROOT / "scripts/play/qs/shots.py"), "thps1-swap", "3", "free", "7600", "700,1500,2500,3500", *keys, "OT_ARCADE=1",
           f"OT_POKE_AT_POLL={pokes}", "OT_WATCH_WORDS=0052dd14,0056dd58,0056a898,0053792c,00561c74"]
    res = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=1500)
    print(res.stdout[-600:])
    text = (ROOT / "build/play/qs/thps1-swap/run.txt").read_text(errors="replace")
    for line in text.splitlines():
        if re.match(r"watch poll|options: (quick start|arcade)|CRASH|FATAL", line) or "ASSERT" in line:
            print(line[:200])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
