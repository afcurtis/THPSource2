"""Arcade's FREE SKATE pages (plans THPS3+4.md L5b), headless in the 64-bit standalone: the Arcade menu -> FREE SKATE -> right PAGES times (frames of each
page) -> enter on the page's first level -> its free skate. With --none the import folder is empty: THPS3's and THPS4's pages are greyed (NOT IMPORTED).
Needs the probe's import folder (build/play/thps34/disc/imported: boot.py --set makes it). Frames and run.txt in build/play/qs/thps34-arcade-PAGES[-none]/.

    .tools/venv/bin/python scripts/play/thps34/arcade.py PAGES [--none] [DELIVERIES] [--import DIR]   (DIR: a launcher import instead)
"""
from __future__ import annotations

import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
PY = str(ROOT / ".tools/venv/bin/python")
sys.path.insert(0, str(ROOT))
from tony.hooks import _wine_z_path


def main() -> int:
    given = None
    if "--import" in sys.argv:
        at = sys.argv.index("--import")
        given = Path(sys.argv[at + 1]).resolve()
        del sys.argv[at : at + 2]
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    none = "--none" in sys.argv
    pages = int(args[0])
    deliveries = int(args[1]) if len(args) > 1 else 4400
    name = f"thps34-arcade-{pages}" + ("-none" if none else "")
    out = ROOT / "build/play/qs" / name
    out.mkdir(parents=True, exist_ok=True)
    scores = out / "highscores.tsv"
    scores.unlink(missing_ok=True)
    imported = ROOT / "build/play/thps34/disc" / ("empty" if none else "imported")
    imported = given or imported
    imported.mkdir(parents=True, exist_ok=True)
    keys = [f"{760 + 20 * k}:down:3" for k in range(3)] + ["840:enter:3"]   # FREE SKATE: the menu's fourth line
    at = 920
    for k in range(pages):
        keys.append(f"{at + 30 * k}:right:3")
    keys.append(f"{at + 30 * pages + 10}:enter:3")
    frames = [*range(860, at + 30 * pages + 40, 10), 1500, deliveries // 2 - 50]   # (a frame's number is not the keys' count: a range, then the level)
    env = ["OT_ARCADE=1", f"OT_SCORES_FILE={_wine_z_path(scores)}", f"OT_IMPORT_DIR={_wine_z_path(imported)}"]
    cmd = [PY, str(ROOT / "scripts/play/qs/shots.py"), name, "3", "free", str(deliveries), ",".join(str(f) for f in frames), *keys, *env]
    res = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=1500, check=False)
    print(res.stdout[-600:])
    text = (out / "run.txt").read_text(errors="replace")
    for row in text.splitlines():
        if "level set" in row or "level select" in row or "refused" in row:
            print(row[:200])
    return 0


if __name__ == "__main__":
    sys.exit(main())
