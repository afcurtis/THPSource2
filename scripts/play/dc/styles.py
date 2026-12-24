"""Two skaters in THPS1 styles from the Dreamcast disc (plans dreamcastTHPS1.md D5) in Split Screen on THPS1's Warehouse: ollies, grabs, flips, bails, and a sheet of both.

    .tools/venv/bin/python scripts/play/dc/styles.py TAG ROW:STYLE ROW:STYLE [pc] [VAR=value ...]      e.g.  hm 0:hawk 8:muska
      -> build/play/dc/styles/TAG.png, frames and output.txt in build/play/shots/split/dc-TAG/

ROW: the skater's (runtime/style_models.hpp kStyles). The import is build/dc/imported/America (dc/list_disc.py in the README). `pc`: Texture set on PSX, the PC game's models.
Player one is controller 1 and player two controller 2: the numpad is player two's key set, so player one's session keys do nothing here. A frame's number is about 50 lower than the poll it shows.
"""
from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tony.hooks import _wine_z_path

OLLIE, GRAB, FLIP, GRIND = 0, 1, 2, 3   # SDL's button numbers


def script() -> str:
    lines = [(200, f"200 {pad} axis 1 -32000") for pad in ("pad", "pad2")]

    def press(poll: int, button: int, hold: int) -> None:
        for pad in ("pad", "pad2"):
            lines.extend([(poll, f"{poll} {pad} down {button}"), (poll + hold, f"{poll + hold} {pad} up {button}")])

    for i, poll in enumerate(range(330, 1800, 120)):
        press(poll, OLLIE, 14)
        press(poll + 18, *((GRAB, 30), (FLIP, 6), (GRAB, 90), (GRIND, 60))[i % 4])   # (the long grab is held to the ground)
    return "\n".join(text for _, text in sorted(lines, key=lambda line: line[0])) + "\n"


def main() -> int:
    if len(sys.argv) < 4:
        print(__doc__)
        return 2
    tag, (row1, style1), (row2, style2) = sys.argv[1], sys.argv[2].split(":"), sys.argv[3].split(":")
    out = ROOT / "build/play/dc/styles"
    out.mkdir(parents=True, exist_ok=True)
    keys = out / f"{tag}.txt"
    keys.write_text(script())
    frames = [250] + [poll + after for poll in range(330, 1800, 120) for after in (-20, 5, 40)]
    split = f"mode=5,layout=side,p2={row2}:0,hcap=0:0,time=2,style1=thps1:{style1},style2=thps1:{style2},deck1=thps1:b1hawk05,deck2=thps1:b1hawk01"
    env = [f"OT_QUICK_START=0,{row1}", "OT_LEVEL_SET=thps1", "OT_PARK_UNLIMITED=1", "OT_RETAIL_FIXES=1", "OT_ANISOTROPY=16", "OT_MSAA=4", "OT_ALPHA_TO_COVERAGE=1", "OT_SUPERSAMPLE=2",
           f"OT_IMPORT_DIR={_wine_z_path(ROOT / 'build/dc/imported/America')}", f"OT_SPLIT_SCREEN={split}", "OT_P1_INPUT=pad1", "OT_P2_INPUT=pad2", f"OT_INPUT_LOG={_wine_z_path(keys)}",
           *(["OT_PSX_TEXTURES=1"] if "pc" in sys.argv[4:] else []), *(a for a in sys.argv[4:] if "=" in a)]
    subprocess.run([str(ROOT / ".tools/venv/bin/python"), str(ROOT / "scripts/play/shots/split_screen.py"), f"dc-{tag}", "0", "1900", ",".join(map(str, frames)), *env],
                   cwd=ROOT, timeout=1500, check=False, capture_output=True)
    folder = ROOT / "build/play/shots/split" / f"dc-{tag}"
    text = (folder / "output.txt").read_text(errors="replace")
    print("\n".join(dict.fromkeys(line[:200] for line in text.splitlines() if re.match(r"style:|deck:|split: round|game: ASSERT|CRASH|FATAL|trick input", line))))
    cells = []
    for path in sorted(folder.glob("frame_*.png")):
        picture = Image.open(path).convert("RGB")
        wide, high = picture.size
        cells += [picture.crop((x - wide * 15 // 100, high * 32 // 100, x + wide * 15 // 100, high * 87 // 100)).resize((200, 275)) for x in (wide // 4, 3 * wide // 4)]
    if cells:
        sheet = Image.new("RGB", (200 * 8, 275 * ((len(cells) + 7) // 8)))
        for k, cell in enumerate(cells):
            sheet.paste(cell, (k % 8 * 200, k // 8 * 275))
        sheet.save(out / f"{tag}.png")
        print(out / f"{tag}.png")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
