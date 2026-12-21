"""Arcade SPEED RUN on THPS3's levels (plans THPS3goals.md G5), headless in the 64-bit standalone through the real menus, with a launcher import (goals.bin).

Run 1: SPEED RUN (THPS2's page, on NY City), right (THPS3's), Enter: Foundry; OT_SPEED_RUN_TEST gives every goal at 1 s; results, initials, the board's line
(speedrun_cash, row 0 and the set column thps3, ten splits; key times are polls, about two deliveries each). Run 2: the same file, Foundry again, two goals at 0.5 s, END RUN: the unfinished run's screen (they beat run 1's splits). Frames in build/play/qs/thps3-speed-N/ (run.txt beside them).

    .tools/venv/bin/python scripts/play/thps34/arcade_speed.py [IMPORT_DIR]   # default the test install's Data/Imported
"""
from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
PY = str(ROOT / ".tools/venv/bin/python")
sys.path.insert(0, str(ROOT))
from tony.hooks import _wine_z_path

FAILED = []


def expect(text: str, what: str) -> None:
    good = what in text
    print(("ok   " if good else "FAIL ") + what)
    if not good:
        FAILED.append(what)


def run(number: int, deliveries: int, frames: str, keys: list[str], extra: list[str], imported: Path, data: Path) -> str:
    name = f"thps3-speed-{number}"
    env = ["OT_ARCADE=1", "OT_INITIALS=TST", f"OT_SCORES_FILE={_wine_z_path(data / 'highscores.tsv')}", f"OT_IMPORT_DIR={_wine_z_path(imported)}", *extra]
    cmd = [PY, str(ROOT / "scripts/play/qs/shots.py"), name, "3", "free", str(deliveries), frames, *keys, *env]
    subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=2400, check=False)
    text = (ROOT / "build/play/qs" / name / "run.txt").read_text(errors="replace")
    for row in text.splitlines():
        if any(w in row for w in ("CRASH", "FATAL", "ASSERT")):
            print(row[:200])
    return text


def main() -> int:
    install = Path(os.environ.get("OT_TEST_INSTALL", "/mnt/c/VSCode/THPS2/THPSource2-test"))
    imported = Path(sys.argv[1]) if len(sys.argv) > 1 else install / "Data/Imported"
    data = ROOT / "build/play/qs/thps3-speed-data"
    data.mkdir(parents=True, exist_ok=True)
    for old in data.glob("*.tsv"):
        old.unlink()
    menu = ["750:down:2", "770:down:2", "820:enter:2", "900:right:3"]
    enters = [f"{t}:enter:2" for t in range(3000, 9000, 400)]
    text = run(1, 10000, "850:1000:25", [*menu, "1000:enter:2", *enters], ["OT_SPEED_RUN_TEST=60"], imported, data)
    expect(text, "options: quick start: goals speed run, level 0")
    expect(text, "speed run on level 0: every goal and the cash (goal mask 1023)")
    expect(text, "speed run: every goal and the cash in 0:01.00")
    expect(text, "splits 10")
    expect(text, "scores: recorded speedrun_cash Foundry")
    scores = (data / "highscores.tsv").read_text(errors="replace") if (data / "highscores.tsv").exists() else ""
    expect(scores, "\tspeedrun_cash\t0\tFoundry\t")   # (row 0 with the set column thps3: id 23)
    expect(scores, "thps3")
    pause = ["5000:esc:2", "5050:down:2", "5100:down:2", "5150:down:2", "5200:down:2", "5250:enter:2"]
    enters = [f"{t}:enter:2" for t in range(3000, 4800, 400)]
    text = run(2, 12000, "850:1000:25", [*menu, "1000:enter:2", *enters, *pause, "5500:enter:2"],
               ["OT_SPEED_RUN_TEST=30", "OT_SPEED_RUN_TEST_GOALS=0x3"], imported, data)
    expect(text, "speed run on level 0: every goal and the cash")
    expect(text, "speed run: ended unfinished, 2 of 10 goals")
    expect(text, "scores: arcade results: SPEED RUN  FOUNDRY | 2 OF 10 GOALS | RUN ENDED - TIME NOT RECORDED")
    print(scores)
    return 1 if FAILED else 0


if __name__ == "__main__":
    sys.exit(main())
