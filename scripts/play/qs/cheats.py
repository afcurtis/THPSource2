"""The cheats in play, headless: .tools/venv/bin/python scripts/play/qs/cheats.py [CASE ...]

Cases (plans Cheats.md M1), each a run of its own: tenfold (Classic, 10x trick points by its pause code: the banner, the run not recorded), stud (Stud by its code: the banner without
"Scores and trophies are off", the run recorded), none (no cheat: no banner, recorded), arcade (the same two codes typed in Arcade's pause menu: nothing happens, the speed run
recorded), forced (Arcade with cheats poked into the list and the words: switched off, recorded). build/play/qs/cheats-CASE/: run.txt, the score file, card_<n>.png (the window with
the banner). About a minute a case.
"""
from __future__ import annotations

import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tony import sdl3
from tony import standalone_boot as sb
from tony import standalone_warehouse as sw

SKATER = 0x054C4158     # player one's object on the Hangar in a quick start (trophies.py)
L1 = 0x47
BUTTONS = {"U": 0xC8, "D": 0xD0, "L": 0xCB, "R": 0xCD, "T": 0x48, "O": 0x4D, "X": 0x50, "S": 0x4B}   # the keyboard's arrows and numpad
TENFOLD, STUD = "TXTUDUTXTUDUTXTUDU", "XTOSTUD"
ESC, ENTER, DOWN = 0x01, 0x1C, 0xD0
SIZE = "640x480"


def typed(at: int, code: str) -> list[dict]:
    """The pause menu, a code with L1 held, back to the game"""
    keys = [{"poll": at, "key": ESC, "hold": 2}, {"poll": at + 60, "key": L1, "hold": 12 * len(code) + 16}]
    keys += [{"poll": at + 70 + 12 * k, "key": BUTTONS[letter], "hold": 5} for k, letter in enumerate(code)]
    return [*keys, {"poll": at + 120 + 12 * len(code), "key": ESC, "hold": 2}]


def ended(at: int) -> list[dict]:
    """The pause menu's End Run (CONTINUE, RETRY, SOUND LEVELS, END RUN), and Enter on what follows"""
    return [{"poll": at, "key": ESC, "hold": 2}, *({"poll": at + 50 + 30 * k, "key": DOWN, "hold": 4} for k in range(3)),
            *({"poll": at + 150 + 100 * k, "key": ENTER, "hold": 4} for k in range(3))]


def play(case: str, polls: int, keys: list[dict], extra: dict[str, str]) -> str:
    out = ROOT / "build/play/qs" / f"cheats-{case}"
    shutil.rmtree(out, ignore_errors=True)
    (out / "saves").mkdir(parents=True)
    env = {"OT_QUICK_START": "0,0", "OT_QUICK_MODE": "single", "OPENTONY_SAVES_DIR": sw._wine_z_path(out / "saves"), "OT_STATS_FILE": sw._wine_z_path(out / "saves/stats.tsv"),
           "OT_SCORES_FILE": sw._wine_z_path(out / "saves/highscores.tsv"), "OT_TROPHIES": sw._wine_z_path(out / "saves/trophies.tsv"), "OT_CHEAT_BANNER": "1", "OT_INITIALS": "TST",
           "OT_TROPHY_SHOTS": sw._wine_z_path(out), "OT_VIDEO_SDL": sw._wine_z_path(sdl3.dll_path("x64").parent) + "\\", "OT_VIDEO_SHOW": "1", "OT_WINDOW_MODE": "borderless",
           "OT_WINDOW_SIZE": SIZE, "OT_ASPECT": "window", "OT_AUDIO": "dummy", "OT_VSYNC": "0", "OT_PACING": "lockstep", **extra}
    _, text = sb.run_standalone(f"cheats-{case}", {"name": case, "deliveries": 2 * polls, "every": 2, "keys": keys, "masks": []}, extra=env)
    (out / "run.txt").write_text(text)
    print(f"== {case}")
    for line in text.splitlines():
        if line.startswith(("cheats:", "video: trophy card", "scores: rec", "scores: run", "trophies: earned")) or "FATAL" in line or "CRASH" in line:
            print("   ", line[:220])
    return text


def main() -> int:
    chosen = sys.argv[1:] or ["tenfold", "stud", "none", "arcade", "forced"]
    run = sb.subprocess.run
    sb.subprocess.run = lambda cmd, **kw: run(["xvfb-run", "-a", "-s", f"-screen 0 {SIZE}x24", *cmd], **kw)
    sb.set_arch("64")
    failures = 0

    def check(what: str, right: bool) -> None:
        nonlocal failures
        failures += 0 if right else 1
        print(f"{'ok  ' if right else 'FAIL'} {what}")

    score = {"OT_POKE_AT_POLL": f"1120:{SKATER + 0x16C:08x}={60_000:#x}"}
    arcade = {"OT_ARCADE": "1", "OT_QUICK_START": "", "OT_QUICK_MODE": "", "OT_SPEED_RUN_TEST": "1200"}
    to_run = [{"poll": at, "key": key, "hold": 2} for at, key in ((750, DOWN), (820, ENTER), (860, ENTER))]
    banner = "video: trophy card cheats"
    if "tenfold" in chosen:
        text = play("tenfold", 1700, [*typed(700, TENFOLD), *ended(1180)], score)
        check("10x: the banner, scores off", f"{banner}: 10x trick points (Scores and trophies are off)" in text)
        check("10x: the run is not recorded, no trophy", "not recorded (cheat on)" in text and "scores: recorded" not in text and "trophies: earned" not in text)
    if "stud" in chosen:
        text = play("stud", 1700, [*typed(700, STUD), *ended(1180)], score)
        check("Stud: the banner, nothing about scores", f"{banner}: Stud ()" in text)
        check("Stud: the run is recorded", "scores: recorded single The Hangar 60000" in text)
    if "none" in chosen:
        text = play("none", 1700, ended(1180), score)
        check("no cheat: no banner, recorded", banner not in text and "cheats: on" not in text and "scores: recorded single The Hangar 60000" in text)
    if "arcade" in chosen:
        text = play("arcade", 3600, [*to_run, *typed(1250, TENFOLD), *typed(1650, STUD)], {**arcade, "OT_WATCH_WORDS": "0056c574,00561bfc"})
        check("Arcade: both codes were typed", "-> d7dda9e0" in text and "-> a9411ee9" in text)   # the rolling hash
        check("Arcade: the codes do nothing", banner not in text and "cheats:" not in text)
        check("Arcade: the run is recorded", "scores: recorded speedrun" in text)
    if "forced" in chosen:
        pokes = f"600:{0x0056A374 + 4 * 14:08x}=0x10000,1200:{0x0056A374 + 4 * 5:08x}=0x10000,1200:0056b760=0x1"
        text = play("forced", 3600, to_run, {**arcade, "OT_POKE_AT_POLL": pokes})
        check("Arcade: forced cheats are switched off, no banner", "cheats: none outside Classic Mode, switched off: Moon physics" in text and banner not in text)
        check("Arcade: the run is recorded", "scores: recorded speedrun" in text)
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
