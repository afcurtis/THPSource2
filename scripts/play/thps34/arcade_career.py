"""Arcade CAREER on THPS3's levels (plans THPS3goals.md G4), headless in the 64-bit standalone through the real menus, with a launcher import (goals.bin).

Run 1, no progress file: CAREER, left (THPS1's page, locked: Enter does nothing), right twice (THPS3's), Enter: Foundry; OT_CAREER_TEST gives five goals;
the run's end, the file's row 23. Run 2, the same file: Los Angeles open on THPS3's page and played, starting with none of Foundry's goals in the row.
Run 3, no import: THPS3's page greyed. Frames of the pages in build/play/qs/thps3-career-N/ (run.txt beside them).

    .tools/venv/bin/python scripts/play/thps34/arcade_career.py [IMPORT_DIR]   # default the test install's Data/Imported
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


def run(number: int, deliveries: int, frames: str, keys: list[str], imported: Path, data: Path) -> str:
    name = f"thps3-career-{number}"
    env = ["OT_ARCADE=1", "OT_INITIALS=TST", f"OT_SCORES_FILE={_wine_z_path(data / 'highscores.tsv')}", f"OT_IMPORT_DIR={_wine_z_path(imported)}"]
    if number == 1:
        env.append("OT_CAREER_TEST=60:0x1f")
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
    data = ROOT / "build/play/qs/thps3-career-data"
    data.mkdir(parents=True, exist_ok=True)
    for old in data.glob("*.tsv"):
        old.unlink()
    empty = ROOT / "build/play/thps34/disc/empty"
    empty.mkdir(parents=True, exist_ok=True)
    pages = ["750:enter:2", "850:left:3", "900:enter:2", "950:right:3", "1000:right:3"]
    text = run(1, 12000, ",".join(map(str, [*range(800, 1100, 20), *range(5000, 5800, 100)])), [*pages, "1100:enter:2", "5500:enter:2"], imported, data)
    expect(text, "challenge: career: THPS3's levels are in, $113,250 in all")
    expect(text, "mode 4, level 14: LOCKED  GET 5 GOALS ON PHILADELPHIA")
    expect(text, "mode 4, level 23: GOALS 0 OF 10  GET 5 FOR LOS ANGELES, CASH $0 OF $113,250")
    expect(text, "career: a CAREER run on level 23 (0 of 10 goals got)")
    expect(text, "career: level 23 has 5 of 10 goals")
    expect(text, "options: arcade: status 0xb")   # the goals screen, then Enter: the end menu (the run's score is 0: not recorded)
    expect(text, "options: arcade: status 0xe")
    progress = (data / "arcade_career.tsv").read_text() if (data / "arcade_career.tsv").exists() else ""
    expect("\n" + progress, "\n0\t23\t31\t")
    text = run(2, 4400, "800:1000:20", ["750:enter:2", "850:right:3", "900:down:2", "950:enter:2"], imported, data)
    expect(text, "mode 4, level 24: GOALS 0 OF 10  GET 5 FOR SUBURBIA, CASH $1,100 OF $113,250")
    expect(text, "career: a CAREER run on level 24 (0 of 10 goals got)")
    expect(text, "career: a run starts with 0 goals got (goal mask 0)")
    text = run(3, 2400, "800:1100:20", ["750:enter:2", "850:right:3", "950:enter:2", "1000:down:2"], empty, data)
    print("run 3 stop: " + ("a run started: FAIL" if "a CAREER run on" in text else "ok   Enter does nothing on the greyed page"))
    print(progress)
    return 1 if FAILED or "a CAREER run on" in text else 0


if __name__ == "__main__":
    sys.exit(main())
