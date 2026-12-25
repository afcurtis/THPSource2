"""The game started over damaged files, headless: python scripts/play/fuzz/damaged.py WHOLE_SAVES [FIRST_SEED [COUNT]] [--only CASE] [VAR=value ...]

WHOLE_SAVES: a folder of good files to damage (a player's Saves copied, *.SAV and *.PRK among them, THPSource2.ini, gaps.bin); only read. Each seed copies them to build/play/fuzz/damaged-SEED/saves,
damages them (missing, empty, cut short, zeros, random bytes, huge, a folder in the file's place, read-only) and walks the menus that read them at random: Saved Data, the Park Editor, Arcade,
a quick start. One line a seed, the faults after it; a career file the game had to give up on must still be there afterwards (lost: ...)."""
from __future__ import annotations

import random
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mixes import FAULT, KNOWN, ROOT, sb, sw
from soak import KEY, Script, menu, ride, run_whole

WAYS = ["whole", "missing", "empty", "short", "zeros", "bytes", "noise", "huge", "folder", "read-only"]


def damage(path: Path, way: str, rng: random.Random) -> None:
    data = bytearray(path.read_bytes())
    if way == "missing":
        path.unlink()
        return
    if way == "folder":
        path.unlink()
        path.mkdir()
        return
    if way == "empty":
        data.clear()
    elif way == "short" and data:
        del data[rng.randrange(len(data)):]
    elif way == "zeros":
        at = rng.randrange(len(data) + 1)
        data[at:] = bytes(len(data) - at)
    elif way == "bytes" and data:
        for _ in range(rng.randrange(1, 60)):
            data[rng.randrange(len(data))] = rng.randrange(256)
    elif way == "noise" and data:   # the header kept, the rest anything
        at = min(rng.choice([0, 4, 0x200, 0x210]), len(data))
        data[at:] = rng.randbytes(len(data) - at)
    elif way == "huge":
        data += data[-min(len(data), 4000):] * (20_000_000 // max(1, min(len(data), 4000)))
    path.write_bytes(data)
    if way == "read-only":
        path.chmod(0o444)


def main() -> int:
    words = sys.argv[1:]
    only = ""
    if "--only" in words:
        k = words.index("--only")
        only = words[k + 1]
        del words[k:k + 2]
    whole = Path(words.pop(0))
    given = dict(w.split("=", 1) for w in words if "=" in w)
    numbers = [int(w) for w in words if "=" not in w]
    first, count = (numbers + [1, 8][len(numbers):])[:2]
    code = [0]

    def kept(command, **options):
        done = run_whole(command, 200, **options)
        code[0] = done.returncode
        return done

    sb.subprocess.run = kept
    bad = 0
    for seed in range(first, first + count):
        rng = random.Random(seed)
        out = ROOT / "build/play/fuzz" / f"damaged-{seed}"
        shutil.rmtree(out, ignore_errors=True)
        saves = out / "saves"
        saves.mkdir(parents=True)
        said = []
        for path in sorted(whole.iterdir()):
            if not path.is_file():
                continue
            shutil.copyfile(path, saves / path.name)
            way = only or rng.choice(WAYS if rng.random() < 0.8 else ["whole"])
            damage(saves / path.name, way, rng)
            said.append(f"{path.name}: {way}")
        there = {p.name for p in saves.iterdir()}
        kind = ["saved data", "park", "arcade", "quick"][seed % 4]
        polls, script = 5000, Script()
        at = 1200
        if kind in ("saved data", "park"):
            for n in range(6 if kind == "saved data" else 5):
                script.key(530 + 30 * n, KEY["right"], 5)
            script.key(720, KEY["enter"], 5)
            at = 900
        while at < polls - 100:
            at = menu(rng, script, at, rng.randrange(3, 14), 40)
            if kind != "saved data":
                at = ride(rng, script, at + 5, at + rng.randrange(20, 300))
                at = script.key(at, KEY["esc"], 3) + 15
        (out / "input.txt").write_text(script.text())
        z = sw._wine_z_path
        env = {"OPENTONY_SETTINGS": z(saves / "THPSource2.ini"), "OPENTONY_SAVES_DIR": z(saves), "OPENTONY_CONFIG_DIR": z(saves), "OT_SCORES_FILE": z(saves / "highscores.tsv"), "OT_SCORES_IN_GAME": "1",
               "OT_STATS_FILE": z(saves / "stats.tsv"), "OT_TROPHIES": z(saves / "trophies.tsv"), "OT_TROPHY_POPUPS": "1", "OT_INITIALS": "TST", "OT_RETAIL_FIXES": "1", "OT_PARK_UNLIMITED": "1",
               "OT_REMEMBER_CAMERA": "1", "OT_CAMERA_VIEWS": "6", "OT_FRAME_RATE": "60", "OT_NEW_GAP": "1", "OT_INPUT_LOG": z(out / "input.txt")}
        if kind == "arcade":
            env |= {"OT_ARCADE": "1", "OT_ARCADE_TEST_PLAY": "0"}
        if kind == "quick":
            env |= {"OT_QUICK_START": "0,0", "OT_QUICK_MODE": "single", "OT_QUICK_TRICKS": rng.randbytes(53).hex()}
        env |= given
        began = time.time()
        try:
            finished, text = sb.run_standalone(f"damaged-{seed}", {"name": f"damaged-{seed}", "deliveries": 2 * polls + 2000, "every": 2000, "keys": [], "masks": []}, extra=env)
        except subprocess.TimeoutExpired as over:
            finished, code[0] = False, -1
            text = "".join(part.decode(errors="replace") if isinstance(part, bytes) else part or "" for part in (over.stdout, over.stderr)) + "\nTIMEOUT\n"
        (out / "run.txt").write_text(text)
        left = "quit to the launcher" in text and not finished and code[0] == 0
        bad += not (finished or left)
        state = "ok" if finished else "left" if left else "HANG" if code[0] == -1 else f"STOPPED (exit {code[0]})"
        print(f"damaged {seed} {kind}: {state} | {', '.join(said)} | {time.time() - began:.0f}s | {sw.fatal_line(text)[:200]}", flush=True)
        for name in sorted(there - {p.name for p in saves.iterdir()}):
            print(f"    lost: {name}", flush=True)
        for line in sorted({line[:220] for line in text.splitlines() if FAULT.search(line) and not KNOWN.search(line)})[:8]:
            print(f"    {line}", flush=True)
    return bad


if __name__ == "__main__":
    sys.exit(main())
