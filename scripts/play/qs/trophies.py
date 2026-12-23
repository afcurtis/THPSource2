"""Trophies earned in play, headless: .tools/venv/bin/python scripts/play/qs/trophies.py [NAME]

Hangar quick starts on one new save folder (build/play/qs/NAME/saves). First a free skate: Hawk's The 900 and three flips in one long air (the fall held off by
pokes) land as a 33,800 point line; the same with a short air bails. The same again in a second start: nothing new. A speed run given its goals (OT_SPEED_RUN_TEST). A single
session given its score, the game closed in its initials entry. Then, in a folder of its own, the
first run again with a cheat on: nothing. Last OT_TROPHY_PREVIEW. Checks the log and run.txt's `trophies:` lines and prints them; about a minute.
"""
from __future__ import annotations

import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(ROOT), str(ROOT / "scripts/play/moves")]
from moves import run
from tricks import ARROWS, BUTTON, FULL, JUMP, catalog, tables

from tony import standalone_warehouse as sw

SKATER = 0x054C4158     # player one's object on the Hangar in a quick start (0x0056a960)
CHEAT = 0x0056A374 + 4 * 3   # the cheat list's entry 3; +2 is on
IMPORTED = ROOT / "build/psx-assets/imported"


def line(at: int, air: int = 190) -> tuple[list[dict], list[str], str]:
    """The keys and pokes of the line from poll `at` with `air` polls before the fall, and the trick set that has its tricks on known buttons"""
    _, tricks = catalog(str(IMPORTED))
    ordinary, special = tables()
    block = [0xFF] * 0x35
    combo = next(k for k, c in enumerate(special) if c[-1] != 12 and {c[0], c[1]} != {1, 2})
    block[0x2B], block[0x30] = tricks["the 900"][0], combo
    flips = ["kickflip", "heelflip", "impossible"]
    for slot, name in enumerate(flips, 6):
        block[slot] = tricks[name][0]
    keys, pokes = [{"poll": at, "key": JUMP, "hold": 6}], [f"{at - 2}:{SKATER + 0x2F70:08x}={FULL:#x}"]
    at += 16
    pokes += [f"{poll}:{SKATER + 0x50:08x}=0x0" for poll in range(at, at + air)]
    at += 4

    def press(codes: list[int]) -> None:
        nonlocal at
        *directions, button = codes
        for k, d in enumerate(directions):
            last = k + 1 == len(directions)
            keys.extend({"poll": at, "key": code, "hold": 8 if last else 4} for code in ARROWS[d])
            at += 4 if last else 8
        keys.append({"poll": at, "key": BUTTON[button], "hold": 8})

    press(special[combo])
    at += 80
    for slot, _ in enumerate(flips, 6):
        press(ordinary[slot])
        at += 30
    return keys, pokes, bytes(block).hex()


def main() -> int:
    name = sys.argv[1] if len(sys.argv) > 1 else "trophies"
    out = ROOT / "build/play/qs" / name
    failures = 0

    def play(tag: str, folder: str, polls: int, keys: list[dict], extra: dict[str, str]) -> tuple[list[str], list[str]]:
        saves = out / folder
        env = {"OT_QUICK_START": "0,0", "OT_QUICK_MODE": "", "OT_IMPORT_DIR": sw._wine_z_path(IMPORTED), "OPENTONY_SAVES_DIR": sw._wine_z_path(saves),
               "OT_STATS_FILE": sw._wine_z_path(saves / "stats.tsv"), "OT_SCORES_FILE": sw._wine_z_path(saves / "highscores.tsv"),
               "OT_TROPHIES": sw._wine_z_path(saves / "trophies.tsv"), **extra}
        text = run(f"{name}-{tag}", polls, keys, env)
        (out / f"{tag}.txt").write_text(text)
        print(f"== {tag}")
        for said in text.splitlines():
            if said.startswith("trophies:") or re.search(r"FATAL|CRASH", said):
                print(said[:200])
        log = saves / "trophies.tsv"
        return re.findall(r"^trophies: earned (\S+)", text, re.MULTILINE), log.read_text().splitlines() if log.exists() else []

    def check(what: str, right: bool) -> None:
        nonlocal failures
        failures += 0 if right else 1
        print(f"{'ok  ' if right else 'FAIL'} {what}")

    shutil.rmtree(out, ignore_errors=True)
    for folder in ("saves", "cheat"):
        (out / folder).mkdir(parents=True)
    keys, pokes, block = line(420)
    bail_keys, bail_pokes, _ = line(800, 45)
    keys, pokes = keys + bail_keys, pokes + bail_pokes
    combo = {"OT_QUICK_TRICKS": block, "OT_POKE_AT_POLL": ",".join(pokes)}
    earned, log = play("first", "saves", 1200, keys, combo)
    check("the first level and the first combo", earned == ["sk.dropping_in", "sk.linked_up"])
    check("logged once each, as played", [entry.split("\t")[0::2] for entry in log[1:]] == [["sk.dropping_in", "play", "0"], ["sk.linked_up", "play", "0"]])
    print("\n".join(entry for entry in (out / "saves/stats.tsv").read_text().splitlines() if re.search(r"\tline_|bailed_line|best_combo|longest_line", entry)))
    earned, again = play("second", "saves", 1200, keys, combo)
    check("nothing twice", not earned and again == log)
    earned, log = play("speedrun", "saves", 1500, [], {"OT_QUICK_MODE": "speedrun", "OT_SPEED_RUN_TEST": "60"})
    check("a speed run", "sk.against_the_clock" in earned and len(log) == 3 + len(earned))
    run_end = {"OT_QUICK_MODE": "single", "OT_POKE_AT_POLL": f"3000:{SKATER + 0x16C:08x}={60_000:#x}"}
    before = len(log)
    earned, log = play("closing", "saves", 4300, [], run_end)
    check("a run still held for its initials when the game closes", "sk.on_the_board" in earned and len(log) == before + len(earned))
    earned, log = play("cheat", "cheat", 1200, keys, {**combo, "OT_POKE_AT_POLL": ",".join([f"60:{CHEAT:08x}=0x10000", *pokes])})
    check("with a cheat on nothing", not earned and not log and "\tTony Hawk\t1\t" in (out / "cheat/stats.tsv").read_text())
    earned, log = play("preview", "cheat", 400, [], {"OT_TROPHY_PREVIEW": "100:sk.six_figures,t2.thps2_platinum"})
    check("a preview is not logged", (out / "preview.txt").read_text().count("not logged") == 2 and "six_figures" not in "".join(log))
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
