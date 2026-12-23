"""Arcade's THPS1 levels (plans thps1.md T3), headless in the 64-bit standalone: the Arcade menu -> a mode (0 FREE SKATE, 1 SINGLE SESSION, 2 SPEED RUN) -> its level list ->
DOWNS presses of down from where the cursor starts (New York in free skate and single, the Hangar in speed run; the list scrolls
past 14 lines, THPS1's after its heading) -> enter. With --speed the goals are given at 10 s of the run (OT_SPEED_RUN_TEST) so a Goals
Speed Run ends and its line is written. Frames and run.txt in build/play/qs/thps1-arcade-MODE-LINE/; the score file printed.

    .tools/venv/bin/python scripts/play/thps1/arcade.py MODE DOWNS [--speed] [DELIVERIES]
"""
from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
PY = str(ROOT / ".tools/venv/bin/python")


def main() -> int:
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    speed = "--speed" in sys.argv
    mode, line = int(args[0]), int(args[1])
    deliveries = int(args[2]) if len(args) > 2 else 5200
    name = f"thps1-arcade-{mode}-{line}"
    scores = ROOT / "build/play/qs" / name / "highscores.tsv"
    scores.parent.mkdir(parents=True, exist_ok=True)
    scores.unlink(missing_ok=True)
    menu = {0: 4, 1: 2, 2: 1}[mode]   # the mode's line under CAREER
    keys = [f"{760 + 20 * k}:down:3" for k in range(menu)] + [f"{780 + 20 * menu}:enter:3"]
    at = 840 + 20 * menu
    keys += [f"{at + 30 + 20 * k}:down:3" for k in range(line)]
    keys.append(f"{at + 40 + 20 * line}:enter:3")
    env = ["OT_ARCADE=1", f"OT_SCORES_FILE={scores}"]
    if speed:
        env.append("OT_SPEED_RUN_TEST=600")
    shots = f"{at + 20},{at + 30 + 20 * line},1400,1800,2200,{deliveries // 2 - 50}"
    cmd = [PY, str(ROOT / "scripts/play/qs/shots.py"), name, "3", "free", str(deliveries), shots, *keys, *env]
    res = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=1500, check=False)
    print(res.stdout[-400:])
    text = (ROOT / "build/play/qs" / name / "run.txt").read_text(errors="replace")
    for row in text.splitlines():
        if re.match(r"options: (quick start|arcade)|level set|challenge:|scores:|CRASH|FATAL", row) or "ASSERT" in row:
            print(row[:200])
    if scores.exists():
        print(scores.read_text())
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
