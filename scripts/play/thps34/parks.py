"""Arcade's PARKS page (plans THPS3+4.md L9), headless in the 64-bit standalone: the Arcade menu -> FREE SKATE (THPS2's page) -> LEFT twice (THPS1, then
PARKS: the page order wraps) -> DOWN times -> Enter: the park on that line (0 downs: the first park) -> its free skate. Frames of each page and the park.
Frames and run.txt in build/play/qs/thps34-parks-DOWNS/.

    .tools/venv/bin/python scripts/play/thps34/parks.py [DOWNS] [DELIVERIES]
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
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    downs = int(args[0]) if args else 0
    deliveries = int(args[1]) if len(args) > 1 else 4400
    name = f"thps34-parks-{downs}"
    out = ROOT / "build/play/qs" / name
    out.mkdir(parents=True, exist_ok=True)
    scores = out / "highscores.tsv"
    scores.unlink(missing_ok=True)
    keys = [f"{760 + 20 * k}:down:3" for k in range(3)] + ["840:enter:3", "920:left:3", "950:left:3"]   # FREE SKATE: the menu's fourth line
    at = 980
    for k in range(downs):
        keys.append(f"{at + 12 * k}:down:3")
    enter = at + 12 * downs + 20
    keys.append(f"{enter}:enter:3")
    frames = [900, 940, 970, enter - 5, 1500, deliveries // 2 - 50]
    env = ["OT_ARCADE=1", f"OT_SCORES_FILE={_wine_z_path(scores)}"]
    cmd = [PY, str(ROOT / "scripts/play/qs/shots.py"), name, "3", "free", str(deliveries), ",".join(str(f) for f in frames), *keys, *env]
    res = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=1500, check=False)
    print(res.stdout[-400:])
    text = (out / "run.txt").read_text(errors="replace")
    for row in text.splitlines():
        if "park" in row or "level select" in row or "refused" in row:
            print(row[:200])
    return 0


if __name__ == "__main__":
    sys.exit(main())
