"""Cheats in the places the other cheat scripts do not go, headless, up to four side by side: .tools/venv/bin/python scripts/play/qs/cheats_rest.py [CASE ...]

Cases (plans Cheats.md M4), each a start of its own in a Wine prefix of its own, with cheats_menu.py's keys and pictures:
  skaters   All levels and All skaters from the menu: the hidden skaters in the skater select, the level select
  unlocked  Unlock all cheats from the launcher: the same skaters
  created   Finish career and $5,000 for a created skater, a career saved (its keys past Create Skater's third page have not been run: check the sheet)
  handload  a career begun with launcher cheats on, then the save of launcher_cheats.py `save` loaded by hand among two, then its level (needs `save`)
  codeoff   Perfect balance and 10x from the launcher; their codes typed in a level's pause menu; then a new career (its keys from End Run on have not been run)
  big, kid, plain  Quick Starts with Weight 150 and Big head, Weight 50 and Kid mode, nothing
  typed     Finish every career typed on the main menu's wheel with the makers' code, a career saved, then a level (the makers' code did crash it)
  oncecash  Stud from the launcher, an F8 picture of its first seconds; $5,000 typed in the level: the run is not recorded
  aftercard a trophy card, 10x typed while it shows: the banner after it
  twoplayer Classic's two player game with Perfect balance from the launcher
  splitoff  the launcher's Split Screen with cheats asked for and poked: off
  arcadecareer   Arcade CAREER with cheats poked: off (THPS4's: thps34/arcade_career4.py's word:)
  mixed     Moon physics, Weight 90, 10x, Fast game and Disco mode on in a Classic Quick Start
build/play/qs/cheats-menu-r-CASE/: run.txt, sheet.png, saves/. About a minute a case.
"""
from __future__ import annotations

import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from queue import Queue

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import cheats_menu as cm
import launcher_cheats as lc
from cheats import BUTTONS, L1, TENFOLD
from cheats_menu import Keys, cheats_page

from tony import standalone_boot as sb
from tony import standalone_warehouse as sw

OUT = ROOT / "build/play/qs"
ALL_CAREERS, MAKERS, CASH, PERFECT = "XXXSTUDLUSTXTOXTO", "XXXTUTUXTO", "XDLRDLR", "RULSRUST"
WORDS = {"OT_WATCH_WORDS": cm.WORDS + lc.LISTS + ",0056a86c"}
FORCED = ",".join(f"{{at}}:{cm.LIST + 4 * k:08x}=0x10000" for k in (5, 14)) + ",{at}:0056b760=0x1,{at}:0056b7ec=0x1"


def code(keys: Keys, letters: str) -> Keys:
    """A code with L1 held, where the game listens"""
    keys.keys.append({"poll": keys.at, "key": L1, "hold": 12 * len(letters) + 16})
    keys.keys += [{"poll": keys.at + 10 + 12 * k, "key": BUTTONS[letter], "hold": 5} for k, letter in enumerate(letters)]
    keys.at += 12 * len(letters) + 40
    return keys


def quick(mode: str = "single", level: int = 0) -> dict[str, str]:
    return {"OT_QUICK_START": f"{level},0", "OT_QUICK_MODE": mode}


def case(name: str) -> tuple[Keys, dict[str, str]]:
    env = dict(WORDS)
    if name == "skaters":
        keys = cheats_page().press("down*6 right +10 shot down*2 enter +60 shot +60 enter +60 esc +60 esc +200 right*2 +60 enter +120 " + "shot +110 left " * 6)
        return keys.press("shot +110 " + "right +110 shot " * 6 + "enter +100 enter +140 " + "shot right +90 " * 9 + "+200"), env | {"OT_WATCH_WORDS": "0053c060,0053bef0,0053a514,0056a8e4," + ",".join(f"{0x0056c584 + 4 * k:08x}" for k in range(1))}
    if name == "unlocked":
        return Keys().press("right +60 enter +120 " + "shot +110 left " * 6 + "+200"), env | {"OT_UNLOCK": "cheats"}
    if name == "created":
        keys = Keys().press("right*4 +60 enter +160 enter +400 down*6 +10 enter +200 shot up +20 enter +300 shot up +20 enter +300 shot esc +200 shot right*3 +60 enter +200 shot left*6 +60 shot esc +200 left +40 enter +160 down*5 enter +40 down*10 enter down enter +40 shot +60 enter down*2 enter down enter +40 shot +60 enter +40 ")
        return keys.press(lc.SAVE + " esc +60 esc +200 right +60 enter +200 shot enter +200 shot"), env
    if name == "handload":
        kept = OUT / "cheats-rest-two"
        kept.mkdir(parents=True, exist_ok=True)
        for folder in ("save", "own"):
            for path in lc.saves(folder).glob("*.SAV"):
                (kept / path.name).write_bytes(path.read_bytes())
        keys = Keys().press("+20 shot left +40 enter +160 down*4 enter +120 shot enter +200 shot enter +100 shot enter +100 shot enter +100 shot down +20 enter +160 shot esc +60 esc +200 shot")
        return keys.press("right +60 enter +80 enter +80 enter +80 enter +80 enter +80 enter +80 enter +300 shot +60 shot +60 shot"), env | {"saves_from": str(kept), "OT_CHEATS": "perfectbalance,stud"}
    if name == "codeoff":
        keys = Keys().press("right*2 +60 enter +80 enter +80 enter +80 enter +80 enter +80 enter +80 enter +400 esc +50")
        code(code(keys, TENFOLD), PERFECT).press("shot esc +60 shot esc +50 down*3 +20 enter +150 enter +150 enter +150 shot down*3 enter +150 shot up enter +400 shot left +60 shot enter +120 shot " + "enter +120 shot " * 6 + "+200 shot")
        return keys, env | {"OT_CHEATS": "perfectbalance,10xtrickpoints,moonphysics"}
    if name in ("big", "kid", "plain"):
        return Keys(500).press("+200 shot +60 shot +60 shot +60 shot"), env | quick() | {"OT_CHEATS": {"big": "weight=150,bighead", "kid": "weight=50,kidmode", "plain": ""}[name]}
    if name == "typed":
        keys = code(code(Keys(), MAKERS), ALL_CAREERS).press("left +40 enter +160 down*4 enter +60 shot down enter +200 shot enter +100 enter +100 enter +100 enter +100 shot esc +60 esc +200")
        return keys.press("right*2 +60 enter +80 enter +80 enter +80 enter +80 enter +80 enter +80 enter +300 shot +60 shot +60 shot"), env
    score = {"OT_SCORES_FILE": sw._wine_z_path(OUT / f"cheats-menu-r-{name}/saves/highscores.tsv"), "OT_INITIALS": "TST", "OT_TROPHIES": sw._wine_z_path(OUT / f"cheats-menu-r-{name}/saves/trophies.tsv")}
    shown = {"OT_VIDEO_SHOW": "1", "OT_WINDOW_MODE": "borderless", "OT_WINDOW_SIZE": "1280x1024", "OT_ASPECT": "window", "OT_VSYNC": "0", "OT_PACING": "lockstep", "OT_VIDEO_SHOTS": "1"}
    if name == "oncecash":
        keys = Keys(1000)
        code(keys.press("esc +50"), CASH).press("esc +100 esc +50 down*3 +20 enter +100 enter +100 enter +100")
        return keys, env | quick() | score | shown | {"OT_CHEATS": "stud", "OT_POKE_AT_POLL": f"960:{0x054C4158 + 0x16C:08x}=0xea60",
                                                      "OT_SCREENSHOTS": sw._wine_z_path(OUT / f"cheats-menu-r-{name}"), "OT_SCREENSHOT_AT": "45"}
    if name == "aftercard":
        keys = code(Keys(600).press("esc +50"), TENFOLD).press("esc +700")
        return keys, env | quick() | score | shown | {"OT_TROPHY_POPUPS": "1", "OT_TROPHY_SOUND": "1", "OT_TROPHY_PREVIEW": "600:sk.linked_up,sk.six_figures"}
    if name == "twoplayer":
        keys = Keys().press("right*3 +60 shot enter +200 down*2 shot " + "enter +150 shot " * 8 + "+200 shot +60 shot")
        return keys, env | {"OT_CHEATS": "perfectbalance,moonphysics"}
    if name == "splitoff":
        return Keys(1200).press("shot"), env | quick() | score | {"OT_CHEATS": "moonphysics", "OT_POKE_AT_POLL": FORCED.format(at=450),
                                                                                                 "OT_SPLIT_SCREEN": "mode=1,layout=side,p2=4:0,hcap=0:0,time=1"}
    if name == "arcadecareer":
        keys = Keys(750).press("enter +24 enter +600 shot")
        return keys, env | score | {"OT_ARCADE": "1", "OT_CAREER_TEST": "60:0x1f", "OT_POKE_AT_POLL": FORCED.format(at=1100)}
    if name == "mixed":
        keys = Keys(600).press("space +40 shot +40 up*4 space +60 shot space +60 shot +200 esc +50 down*3 +20 enter +100 enter +100 shot")
        return keys, env | quick() | score | shown | {"OT_CHEATS": "moonphysics,weight=90,10xtrickpoints,fastgame,discomode"}
    raise SystemExit(f"no case {name}")


def main() -> int:
    run = sb.subprocess.run
    sb.subprocess.run = lambda cmd, **kw: run(["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24", *cmd], **kw)
    sb.set_arch("64")
    prefixes: Queue[str] = Queue()
    for k in range(4):
        prefixes.put(str(ROOT / f".tools/wineprefix-head-w0{k}"))

    def one(name: str) -> None:
        prefix = prefixes.get()
        try:
            keys, env = case(name)
            cm.play(f"r-{name}", keys, {"WINEPREFIX": prefix, **env})
            lc.show(OUT / f"cheats-menu-r-{name}/saves")
        finally:
            prefixes.put(prefix)

    names = sys.argv[1:] or ["skaters", "unlocked", "created", "handload", "codeoff", "big", "kid", "plain", "typed", "oncecash", "aftercard", "twoplayer", "splitoff", "arcadecareer", "mixed"]
    with ThreadPoolExecutor(4) as pool:
        list(pool.map(one, names))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
