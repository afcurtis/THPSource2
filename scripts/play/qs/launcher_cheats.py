"""The launcher's cheats in the game and what a career save keeps, headless: .tools/venv/bin/python scripts/play/qs/launcher_cheats.py CASE [...]

Cases (plans Cheats.md M3), each a start of its own as cheats_menu.py's, whose keys and pictures it uses (OT_CHEATS and OT_UNLOCK as the launcher sends them):
  name     Perfect balance, 10x and stats 13 on: its name among the "???", switched off there, then a new career's level: it stays off, the others are on
  save     Perfect balance, Weight 90 and 10x on with Unlock all cheats, Moon physics switched on in the game, a career saved
  load     that save with nothing from the launcher: Moon physics alone is on (needs `save`)
  own      that save with three cheats earned and Perfect balance its own; Perfect balance, Stud and Disco mode on from the launcher, Skip to restart
           switched on in the game; saved over it (needs `save`)
  unlock   Unlock all cheats alone: a career saved, then the skater select on the three hidden skaters
  finish   Finish career and All gaps, saved: cheats_menu.py's keys; what the launcher counts of it: SAVE=... shots/launcher_page.sh
  quick    a Quick Start with Moon physics and stats 13
build/play/qs/cheats-menu-l-CASE/: run.txt, sheet.png, saves/. The 17 cheats of every save it leaves are printed (earned, value).
"""
from __future__ import annotations

import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import cheats_menu as cm
from cheats_menu import cheats_page, play

from tony import standalone_boot as sb

OUT = ROOT / "build/play/qs"
LIST_AT = 0x200 + 0x0056A374 - 0x00568A68   # the cheat list in a .SAV
LISTS = "," + ",".join(f"{cm.LIST + 4 * k:08x}" for k in (3, 5, 7, 8, 14, 15))
SAVE = "esc +60 up +10 enter +60 down enter +200 shot enter +100 enter +100 enter +100 enter +100 shot"


def saves(case: str) -> Path:
    return OUT / f"cheats-menu-l-{case}" / "saves"


def show(folder: Path) -> None:
    for path in sorted(folder.glob("*.SAV")):
        data = path.read_bytes()
        rows = [data[LIST_AT + 4 * k:LIST_AT + 4 * k + 3] for k in range(17)]
        print(f"   save {path.name}: earned {[k for k, r in enumerate(rows) if r[0]]}, values {({k: r[2] for k, r in enumerate(rows) if r[2]})}")


def main() -> int:
    run = sb.subprocess.run
    sb.subprocess.run = lambda cmd, **kw: run(["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24", *cmd], **kw)
    sb.set_arch("64")
    words = {"OT_WATCH_WORDS": cm.WORDS + LISTS}
    for case in sys.argv[1:]:
        keys, env = cheats_page(), dict(words)
        if case == "name":
            keys.press("+20 shot right +20 shot esc +60 esc +200 right +60 enter +80 enter +80 enter +80 enter +80 enter +80 enter +80 enter +300 shot +60 shot +60 shot +60 shot")
            env |= {"OT_CHEATS": "perfectbalance,10xtrickpoints,allstats=13"}
        elif case == "save":
            keys.press("+20 shot down*11 right +20 shot " + SAVE)
            env |= {"OT_CHEATS": "perfectbalance,weight=90,10xtrickpoints", "OT_UNLOCK": "cheats"}
        elif case == "load":
            keys.press("+20 shot +40 shot")
            env |= {"saves_from": str(saves("save"))}
        elif case == "own":
            kept = OUT / "cheats-menu-l-own-from"
            shutil.rmtree(kept, ignore_errors=True)
            kept.mkdir(parents=True)
            data = bytearray(next(saves("save").glob("*.SAV")).read_bytes())
            for k, earned, value in ((3, 1, 0), (5, 1, 1), (9, 1, 0), (14, 0, 0)):
                data[LIST_AT + 4 * k], data[LIST_AT + 4 * k + 2] = earned, value
            (kept / "THPS2 CAREER- OWN.SAV").write_bytes(bytes(data))
            show(kept)
            keys.press("right +20 shot esc +60 up +10 enter +90 down +40 shot enter +240 shot enter +120 shot enter +120 shot enter +120 shot enter +120 shot enter +120 shot")
            env |= {"saves_from": str(kept), "OT_CHEATS": "perfectbalance,stud,discomode"}
        elif case == "unlock":
            keys.press("+20 shot " + SAVE + " esc +60 esc +200 right*2 +60 enter +200 shot right +120 shot right +120 shot right +120 shot right +120 shot")
            env |= {"OT_UNLOCK": "cheats"}
        elif case == "finish":   # (nothing earned, so the first row is 10x: All gaps is the 12th, Private Carrera's line above it, Finish career the 13th)
            keys.press("down*11 enter down enter +20 shot enter down enter down enter +20 shot enter +60 " + SAVE)
        elif case == "quick":
            keys = cm.Keys().press("+400 shot +60 shot +60 shot +60 shot +60 shot")
            env |= {"OT_CHEATS": "moonphysics,allstats=13", "OT_QUICK_START": "1,0", "OT_QUICK_MODE": "single"}
        else:
            raise SystemExit(f"no case {case}")
        play(f"l-{case}", keys, env)
        show(saves(case))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
