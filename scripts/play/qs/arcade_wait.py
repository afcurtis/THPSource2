"""Arcade's runs wait for PLAY on their loading screens (docs/ARCADE_MODE.md "Every run waits for PLAY"), headless through the real menus:

    .tools/venv/bin/python scripts/play/qs/arcade_wait.py [CASE ...] [--import DIR]   # every case, the test install's Data/Imported

Each case picks a level, leaves the screen alone for some 500 polls (it must still be up), presses Enter (the run plays), Retry from the pause menu (no screen that waits), and
END RUN and home where the case has it. Frames of the waiting screen and the run: build/play/qs/wait-CASE/frame_*.png."""
from __future__ import annotations

import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tony.hooks import _wine_z_path

# the menu's line (CAREER, SPEED RUN, SINGLE SESSION, GAP ATTACK, FREE SKATE): a kart opens on FREE SKATE, the pages right of THPS2's (THPS3's, THPS4's; left: THPS1's, the parks), lines down its level list, more variables
CASES: dict[str, tuple[int, int, int, list[str]]] = {
    "free": (4, 0, 0, []),
    "kart": (0, 0, 0, ["OT_RIDE=kart"]),
    "single": (2, 0, 0, []),
    "gaps": (3, 0, 0, []),
    "park": (4, -2, 0, []),
    "career2": (0, 0, 0, []),
    "contest": (0, 1, 1, []),   # THPS3's Rio, opened by the file
    "career3": (0, 1, 0, []),
    "career4": (0, 2, 0, []),
    "speed3": (1, 1, 0, []),
    "speed3-bright": (1, 1, 4, []),
    "career3-got": (0, 1, 0, []),   # goals got before: struck out
    "free4": (4, 2, 0, []),
}
PICK, PRESS, PAUSE = 1300, 2300, 2700


def play(case: str, imported: Path) -> bool:
    line, pages, down, extra = CASES[case]
    keys = [f"{750 + 20 * k}:down:3" for k in range(line)] + ["860:enter:3"]
    keys += [f"{920 + 30 * k}:{'right' if pages > 0 else 'left'}:3" for k in range(abs(pages))]
    keys += [f"{1050 + 30 * k}:down:3" for k in range(down)] + [f"{PICK}:enter:3", f"{PRESS}:enter:3"]
    keys += [f"{PAUSE}:esc:3", f"{PAUSE + 50}:down:3", f"{PAUSE + 100}:enter:3"]
    if case == "free":   # END RUN, the end menu's QUIT: home again, which waits for nothing
        keys += [f"{PAUSE + 600}:esc:3", *(f"{PAUSE + 640 + 30 * k}:down:3" for k in range(3)), f"{PAUSE + 750}:enter:3"]
        keys += [f"{PAUSE + 950}:down:3", f"{PAUSE + 980}:down:3", f"{PAUSE + 1020}:enter:3"]
    name = f"wait-{case}"
    out = ROOT / "build/play/qs" / name
    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob("*.tsv"):
        old.unlink()
    seed = {"career3-got": "0\t23\t75\t0\t0\n", "contest": "0\t23\t1023\t0\t0\n0\t24\t7\t0\t0\n"}.get(case)
    if seed is not None:
        (out / "arcade_career.tsv").write_text("# THPSource2 arcade career v2\nskater\tlevel\tgoals\tcash0\tcash1\n" + seed)
    shots = "1200,1300,1400,1900"   # (a frame's number is not the polls' count, the waiting screen polls more than once a frame: the list, the screen twice, the run)
    env = ["OT_ARCADE=1", "OT_ARCADE_TEST_PLAY=0", "OT_INITIALS=TST", f"OT_SCORES_FILE={_wine_z_path(out / 'highscores.tsv')}", f"OT_IMPORT_DIR={_wine_z_path(imported)}", *extra]
    subprocess.run([sys.executable, str(ROOT / "scripts/play/qs/shots.py"), name, "3", "free", str(2 * (PAUSE + 2000)), shots, *keys, *env], cwd=ROOT, capture_output=True,
                   timeout=2400, check=False)
    for old in out.glob("*.otvh"):
        old.unlink()
    text = (out / "run.txt").read_text(errors="replace")
    waits, gone = text.count("the loading screen waits for PLAY"), text.count("the loading screen is gone")
    picked = re.findall(r"options: quick start: ([a-z ]+, level \d+)", text)
    pressed = "arcade: menu" in text and waits == 1 and gone == 1 and len(picked) >= 2
    # (the pause menu comes up only in play: status 1 after the press, and 0 again after Retry)
    after = text.split("the loading screen is gone")[-1]
    status = re.findall(r"arcade: status 0x([0-9a-f]+)", after)
    good = pressed and "1" in status and (case != "free" or "41" in status) and (case != "contest" or "a CAREER contest on" in text) and "CRASH" not in text and "FATAL" not in text
    print(f"{'ok  ' if good else 'FAIL'} {case}: {' > '.join(picked)}; waits {waits}, gone {gone}, statuses after {' '.join(status[:8])}")
    return good


def main() -> int:
    args = sys.argv[1:]
    imported = Path(os.environ.get("OT_TEST_INSTALL", "/mnt/c/VSCode/THPS2/THPSource2-test")) / "Data/Imported"
    if "--import" in args:
        at = args.index("--import")
        imported = Path(args[at + 1]).resolve()
        del args[at:at + 2]
    done = [play(case, imported) for case in (args or CASES)]   # (every case, also after one that fails)
    return 0 if all(done) else 1


if __name__ == "__main__":
    sys.exit(main())
