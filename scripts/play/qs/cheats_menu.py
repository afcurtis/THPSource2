"""The game's own Cheats menu, headless: .tools/venv/bin/python scripts/play/qs/cheats_menu.py CASE [...]

Cases (plans Cheats.md M2), each a start of its own through the real menus (Options, Cheats), with pictures (sheet.png) and the words the cheats live in:
  rows     nothing earned: every added switch on, left, come back; every one-time cheat with No, then with Yes; saved nowhere
  said     what the one-time cheats say when done, and Esc on the question
  skaters  the hidden skaters' lines below All skaters: nothing earned, then after All skaters, then after All gaps
  opened   the same lines with the launcher's All skaters on
  earned   all 17 earned (poked): the whole list; Stud with All stats, Big head with Kid mode
  level    several on in the menu, then a level of a Single Session (a new career would clear those the original clears): the banner and the skater's words
  save     Perfect balance and Wireframe (earned by a poke), 10x and Low gravity on, a career saved (Options, Saved data) into the scratch folder
  load     that save loaded in a new start with 10x on: the list cheats are back, 10x is off, as in retail
  names    Secret names on, a created skater named Kage: the maker's looks and age
  maker    Developer mode (poked; it has no row) in a Single Session: the game crashes as the level starts (2026-12-27), so it is no menu row
build/play/qs/cheats-menu-CASE/: run.txt, frame_<n>.png, sheet.png, saves/. About a minute a case; side by side with a WINEPREFIX each (.tools/wineprefix-head-w00..w05).
"""
from __future__ import annotations

import os
import shutil
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tony import sdl3
from tony import standalone_boot as sb
from tony import standalone_warehouse as sw
from tony.hal import video

LIST = 0x0056A374
WORDS = "00568a70,0056b760,0056b7f0,0056b7ec,0056a948,00533fa0,0056b7f4,0056a8e4,0056a904,0056a23c,00561bfc"
STEP = 26   # polls from one key to the next


class Keys:
    """Keys one after the other, and pictures between them"""

    def __init__(self, at: int = 500) -> None:
        self.at, self.keys, self.shots = at, [], []

    def press(self, names: str) -> Keys:
        for name in names.split():
            if name == "shot":
                self.shots.append(self.at - 2)
            elif name.startswith("+"):
                self.at += int(name[1:])
            else:
                key, _, times = name.partition("*")
                for _ in range(int(times or 1)):
                    self.keys.append({"poll": self.at, "key": key, "hold": 3})
                    self.at += STEP
        return self


def cheats_page() -> Keys:
    return Keys().press("left +40 enter +160 down*5 shot enter +40")


def play(case: str, keys: Keys, extra: dict[str, str] | None = None, polls: int = 0) -> str:
    out = ROOT / "build/play/qs" / f"cheats-menu-{case}"
    saves = out / "saves"
    kept = (extra or {}).pop("saves_from", None) if extra else None
    shutil.rmtree(out, ignore_errors=True)
    saves.mkdir(parents=True)
    if kept:
        for save in Path(kept).glob("*.SAV"):
            shutil.copy(save, saves)
    env = {"OT_CHEATS_MENU": "1", "OT_CHEAT_BANNER": "1", "OPENTONY_SAVES_DIR": sw._wine_z_path(saves), "OT_STATS_FILE": sw._wine_z_path(saves / "stats.tsv"),
           "OT_TROPHY_SHOTS": sw._wine_z_path(out), "OT_VIDEO_DIR": sw._wine_z_path(out), "OT_VIDEO_SDL": sw._wine_z_path(sdl3.dll_path("x64").parent) + "\\",
           "OT_VIDEO_SHOTS": ",".join(str(f) for f in keys.shots), "OT_WATCH_WORDS": WORDS, "OT_AUDIO": "dummy", **(extra or {})}
    if "WINEPREFIX" in os.environ:
        env.setdefault("WINEPREFIX", os.environ["WINEPREFIX"])
    _, text = sb.run_standalone(f"cheats-menu-{case}", {"name": case, "deliveries": 2 * (polls or keys.at + 60), "every": 2, "keys": keys.keys, "masks": []}, extra=env)
    (out / "run.txt").write_text(text)
    pictures = []
    for path in sorted(out.glob("frame_*.ottx")):
        image = video.read_image(path)
        video.write_png(path.with_suffix(".png"), image.width, image.height, image.rgba())
        path.unlink()
        pictures.append(Image.open(path.with_suffix(".png")).convert("RGB").resize((320, 240)))
    if pictures:
        sheet = Image.new("RGB", (4 * 320, -(-len(pictures) // 4) * 240))
        for k, picture in enumerate(pictures):
            sheet.paste(picture, (k % 4 * 320, k // 4 * 240))
        sheet.save(out / "sheet.png")
    print(f"== {case}: {len(pictures)} of {len(keys.shots)} pictures, {len(list(saves.glob('*.SAV')))} saves")
    for line in text.splitlines():
        if line.startswith(("cheats:", "video: trophy card", "watch", "poll ")) or "FATAL" in line or "CRASH" in line or "assert" in line.lower() or " -> " in line:
            print("   ", line[:200])
    return text


def main() -> int:
    run = sb.subprocess.run
    sb.subprocess.run = lambda cmd, **kw: run(["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24", *cmd], **kw)
    sb.set_arch("64")
    yes_no = "enter shot enter enter down enter +20 shot enter down "   # No; then Yes and its OK
    earned = ",".join(f"450:{LIST + 4 * k:08x}={0x640001 if k == 8 else 1:#x}" for k in range(17))
    lists = "," + ",".join(f"{LIST + 4 * k:08x}" for k in (4, 5, 7, 9, 11))
    for case in sys.argv[1:]:
        keys = cheats_page()
        if case == "rows":
            keys.press("shot right down right down right down right down shot right down right*7 shot down right down right down shot")
            keys.press("enter shot enter down*5 " + yes_no * 4 + "shot enter +40 enter +40 shot up*5 shot up*4 shot up*5 shot")
            play(case, keys)
        elif case == "said":   # (a picture is of a moment up to 80 polls after its key: the frames run ahead of the polls)
            keys.press("down*8 enter shot +120 enter down*5 enter down enter shot +120 enter down*2 enter down enter shot +120 enter enter shot +120 esc shot +120")
            play(case, keys)
        elif case == "skaters":
            keys.press("+20 shot +60 down*9 +20 shot +100 down*2 enter down enter +20 enter up*2 +20 shot +100 up enter enter down*4 +20 shot +100")
            play(case, keys)
        elif case == "opened":
            keys.press("down*12 +20 shot +100")
            play(case, keys, {"OT_CHEATS": "allskaters"})
        elif case == "earned":
            keys.press("+20 shot down right shot down*7 right shot up*4 right shot down*15 +20 shot left +10 shot up*15 +20 shot down*15 right +10 shot up*15 +20 shot")
            keys.press("up*8 +20 shot up*8 +20 shot up*6 +20 shot esc +60 shot")
            play(case, keys, {"OT_POKE_AT_POLL": earned, "OT_WATCH_WORDS": WORDS + lists})
        elif case == "level":
            keys.press("right down right down right down right down right down right*7 +20 shot esc +60 esc +200 shot right*2 +60 enter +80 enter +80 enter +80 enter +80 enter +80 enter +80 enter")
            keys.press("+300 shot +60 shot +60 shot +60 shot +100 space +20 shot +20 shot +20 shot +40 shot")
            play(case, keys)
        elif case == "save":
            keys.press("down*2 right down*4 right down*8 right down*2 right +20 shot esc +60 up +10 enter +60 shot down enter +200 shot enter +100 shot enter +100 shot enter +100 shot enter +100 shot")
            play(case, keys, {"OT_POKE_AT_POLL": earned, "OT_WATCH_WORDS": WORDS + lists})
        elif case == "load":
            keys.press("right +20 shot esc +60 up +10 enter +60 shot enter +200 shot enter +100 shot enter +100 shot enter +100 shot left +40 enter +160 down*5 enter +60 shot down*5 +20 shot down*4 +20 shot")
            play(case, keys, {"saves_from": str(ROOT / "build/play/qs/cheats-menu-save/saves"), "OT_WATCH_WORDS": WORDS + lists})
        elif case == "names":
            keys.press("down*7 right shot esc +60 esc +200 right*5 +60 enter +160 shot enter +400 shot")
            named = keys.at
            keys.press("+30 enter +60 shot enter +60 shot down*2 shot esc +100 shot")
            play(case, keys, {"OT_POKE_AT_POLL": f"{named}:0056a488=0x6567614b,{named}:0056a48c=0x0"})
        elif case == "maker":
            keys = Keys().press("right +60 enter +80 enter +80 enter +80 enter +80 enter +80 enter +80 enter +300 shot")
            keys.keys.append({"poll": keys.at, "key": "up", "hold": 200})
            keys.press("+60 shot +60 shot +60 shot +40 space +15 shot +15 shot +60 esc +60 shot")
            play(case, keys, {"OT_POKE_AT_POLL": "450:0056a86c=0x1", "OT_CHEAT_BANNER": "0"})
        else:
            raise SystemExit(f"no case {case}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
