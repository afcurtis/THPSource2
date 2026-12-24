"""Arcade played by a monkey, headless, with mixes of options: python scripts/play/fuzz/mixes.py [FIRST_SEED [COUNT [POLLS]]] [--install DIR] [VAR=value ...]

Each seed draws a skater (the discs' too), the tricks and moves of one game, styles, deck, ride, frame rate and discs that are there, then a mode, page and level through Arcade's own menus,
and rides, pauses, retries, changes level and quits to the menu at random (OT_INPUT_LOG, keyboard and pad). One line a seed: what was drawn, how it ended, the levels played, and each
line of the run that tells of a fault. Runs: build/play/fuzz/mix-SEED/. --install: whose Data/Imported is read (default OT_TEST_INSTALL). Several at once: one OPENTONY_WORKER each."""
from __future__ import annotations

import os
import random
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tony import standalone_boot as sb
from tony import standalone_warehouse as sw

sb.set_arch("64")
KEYS = {"up": "c8", "down": "d0", "left": "cb", "right": "cd", "enter": "1c", "esc": "01", "jump": "50", "grab": "4d", "kick": "4b", "grind": "48", "l": "47", "r": "49"}
FAULT = re.compile(r"CRASH|FATAL|assert|exception|refused|could not|cannot|not found|Unhandled|out of|overflow|invalid", re.IGNORECASE)
KNOWN = re.compile(r"Mode not found|Failed to turn reverb on|Error: \S+ not found|not four bits|Duplicate texture not tiled")   # the original game's own complaints
NEW = ["thps3:bam", "thps3:wolverine", "thps4:clown", "thps4:chef"]


def script(rng: random.Random, polls: int, mode: int, page: int, line: int) -> tuple[list[str], list[str]]:
    lines: list[str] = []
    said: list[str] = []

    def key(at: int, name: str, hold: int = 3) -> int:
        lines.append(f"{at} key down {KEYS[name]}")
        lines.append(f"{at + hold} key up {KEYS[name]}")
        return at + hold

    at = 600
    for _ in range(mode):
        at = key(at, "down") + 20
    at = key(at + 20, "enter") + 60
    for _ in range(page):
        at = key(at, "right") + 25
    for _ in range(line):
        at = key(at, "down") + 14
    at = key(at + 10, "enter") + 60
    at = key(at + 400, "enter") + 60
    while at < polls - 400:
        kind = rng.random()
        if kind < 0.80:   # ride
            end = at + rng.randrange(100, 700)
            while at < end:
                what = rng.choice(["up", "up", "left", "right", "jump", "jump", "grab", "kick", "grind", "grind", "l", "r", "down", "pad"])
                if what == "pad":
                    button, axis = rng.choice([0, 1, 2, 3, 9, 10]), rng.choice([0, 1, 2, 3, 5])
                    lines.append(f"{at} pad axis {axis} {rng.randrange(0 if axis == 5 else -32767, 32767)}")
                    lines.append(f"{at + 2} pad down {button}")
                    lines.append(f"{at + 8} pad up {button}")
                    lines.append(f"{at + 30} pad axis {axis} 0")
                else:
                    key(at, what, rng.randrange(2, 40))
                at += rng.randrange(4, 40)
        else:             # the pause menu, or whatever is up: a few steps and a press
            at = key(at + 20, "esc") + 40
            steps = rng.randrange(0, 7)
            for _ in range(steps):
                at = key(at, "down") + 14
            at = key(at, "enter") + 40
            for _ in range(rng.randrange(0, 4)):
                at = key(at, rng.choice(["enter", "enter", "down", "right", "esc"])) + 30
            said.append(f"{at}:pause+{steps}")
    lines.sort(key=lambda text: int(text.split()[0]))
    return lines, said


def main() -> int:
    words = sys.argv[1:]
    install = os.environ.get("OT_TEST_INSTALL", "")
    if "--install" in words:
        k = words.index("--install")
        install = words[k + 1]
        del words[k:k + 2]
    extra = dict(w.split("=", 1) for w in words if "=" in w)
    numbers = [int(w) for w in words if "=" not in w]
    first, count, polls = (numbers + [1, 6, 16000][len(numbers):])[:3]
    tricks = os.environ.get("OT_NEW_SKATERS", "")   # as the launcher sends it (a run's env)
    bad = 0
    code = [0]   # the game's own exit code
    run = subprocess.run

    def kept(*args, **words):
        done = run(*args, **words)
        code[0] = done.returncode
        return done
    sb.subprocess.run = kept
    for seed in range(first, first + count):
        rng = random.Random(seed)
        out = ROOT / "build/play/fuzz" / f"mix-{seed}"
        out.mkdir(parents=True, exist_ok=True)
        for old in out.glob("*.tsv"):
            old.unlink()
        skater = rng.choice([*range(13), 17, 18, 19, *NEW])
        moves = rng.choice(["thps1", "thps2", "thps3", "thps4", "match"])
        rate = rng.choice([30, 60, 60, 120, 144, 165])
        kart = rng.random() < 0.15
        mode = 4 if kart else rng.choice([0, 0, 0, 1, 2, 3, 4])   # CAREER, SPEED RUN, GAP ATTACK, SINGLE SESSION, FREE SKATE
        page, line = rng.randrange(0, 4), rng.randrange(0, 9)
        gone = rng.random() < 0.1
        new = skater if isinstance(skater, str) else ""
        ini = out / "THPSource2.ini"
        ini.write_text("\r\n".join(["[Game]", f"QuickSkater={0 if new else skater}", f"NewSkater={new}", f"Moves={moves}", f"ShuffleSkater={int(rng.random() < 0.2)}", "Autokick=2",
                                    "[Arcade]", f"ShuffleStyle={int(rng.random() < 0.6)}", f"Ride={'kart' if kart else 'skater'}", f"TimeOfDay={rng.randrange(0, 6)}", f"Weather={rng.randrange(0, 5)}", ""]))
        events, said = script(rng, polls, 0 if kart else mode, page, line)   # (a kart's menu opens on FREE SKATE)
        (out / "input.txt").write_text("\n".join(events) + "\n")
        env = {"OT_ARCADE": "1", "OT_QUICK_START": "", "OPENTONY_SETTINGS": sw._wine_z_path(ini), "OT_INPUT_LOG": sw._wine_z_path(out / "input.txt"), "OT_FRAME_RATE": str(rate), "OT_INITIALS": "TST",
               "OT_SCORES_FILE": sw._wine_z_path(out / "highscores.tsv"), "OT_STATS_FILE": sw._wine_z_path(out / "stats.tsv"), "OT_TROPHIES": sw._wine_z_path(out / "trophies.tsv"),
               "OT_IMPORT_DIR": sw._wine_z_path(out / "no-discs" if gone else Path(install) / "Data/Imported"), "OT_EXTENDED_FONT_CHARACTERS": "1", "OT_ASPECT": "16:9", "OT_NEW_GAP": "1",
               "OT_TROPHY_POPUPS": "1", "OT_ARCADE_TEST_PLAY": "0", "OT_AUTOKICK": "2", "OT_RETAIL_FIXES": "1", "OT_FOG_DISTANCE": "off", **({"OT_NEW_SKATERS": tricks} if tricks else {}), **extra}
        what = f"skater {skater} moves {moves} {rate} fps{' kart' if kart else ''}{' no discs' if gone else ''} mode {mode} page {page} line {line}"
        try:
            finished, text = sb.run_standalone(f"mix-{seed}", {"name": f"mix-{seed}", "deliveries": polls, "every": 64, "keys": [], "masks": []}, extra=env)
        except subprocess.TimeoutExpired:
            finished, text = False, "TIMEOUT"
        (out / "run.txt").write_text(text)
        loads = re.findall(r"options: arcade: pick.*|options: quick start.*|options: the level select.*", text)
        faults = sorted({row[:200] for row in text.splitlines() if FAULT.search(row) and not KNOWN.search(row)})
        left = "quit to the launcher" in text and not finished and code[0] == 0
        good = finished or left
        bad += not good
        print(f"seed {seed}: {'ok' if finished else 'left' if left else f'STOPPED (exit {code[0]})'} | {what} | {len(loads)} picks, {len(said)} pauses | {sw.fatal_line(text)[:200]}", flush=True)
        for row in faults[:8]:
            print(f"    {row}", flush=True)
    return bad


if __name__ == "__main__":
    sys.exit(main())
