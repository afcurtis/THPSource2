"""Each THPS1 level booted in the 64-bit standalone: PARTYMOD's row written over row 0 at poll 0 (rows.py pokes), a quick start into level 0,
seeded random riding (arrows held, numpad trick and ollie keys) for about two minutes, frames kept, Powerup_Construct and the hide watched.

    .tools/venv/bin/python scripts/play/thps1/boot.py [K ...] [--set] [--mode free|single|competition] [--seed N] [--deliveries N] [--poke P:ADDR=V,...] [VAR=value ...]

--set (T2 on): no pokes; OT_LEVEL_SET=thps1 and a quick start into row K, the game's own THPS1 set (rows, gaps, banks, fixes). Outputs go to
build/play/thps1/set/K/ instead of boot/K/.

Streets (7) needs `--poke 0:00524e60=0x61765f63,0:00524e64=0x6e` (the bus's model `c_bus` -> `c_van`, PARTYMOD's Streets fix): without it the
level crashes as it starts (SkaterKit::animation_cycle on the bus, whose region SkSF has not).

K: 0..8 in PARTYMOD's order (Warehouse, School, Mall, Skate Park, Downtown, Downhill Jam, Burnside, Streets, Roswell); default all nine.
Writes build/play/thps1/boot/K/{run.txt,frame_*.png} and one summary line a level: finished, polls, the stop, powerup kinds constructed,
"Bad powerup type" asserts, other asserts. Runs one level at a time (each ~1 minute).
"""
from __future__ import annotations

import collections
import random
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
PY = str(ROOT / ".tools/venv/bin/python")
NAMES = ["Warehouse", "School", "Mall", "Skatepark Chicago", "Downtown", "Downhill Jam", "Burnside", "Streets", "Roswell"]
# DirectInput: numpad 2/4/6/8 and 5 (the default keyboard's face buttons)
TRICK_KEYS = ["0x50", "0x4b", "0x4d", "0x48", "0x4c"]


def keys_for(seed: int, polls: int) -> list[str]:
    rng = random.Random(seed)
    out = []
    at = 60
    while at < polls - 40:                       # forward in long holds
        hold = rng.randrange(60, 300)
        out.append(f"{at}:up:{hold}")
        at += hold + rng.randrange(0, 30)
    at = rng.randrange(80, 140)
    while at < polls - 40:                       # steering
        hold = rng.randrange(8, 60)
        out.append(f"{at}:{rng.choice(['left', 'right'])}:{hold}")
        at += hold + rng.randrange(10, 90)
    at = rng.randrange(80, 160)
    while at < polls - 40:                       # ollies and tricks
        hold = rng.randrange(3, 20)
        out.append(f"{at}:{rng.choice(TRICK_KEYS)}:{hold}")
        at += hold + rng.randrange(15, 80)
    return out


def main() -> int:
    args = sys.argv[1:]
    mode, seed, deliveries, levels, extra, more_pokes, use_set = "free", 1, 7600, [], [], [], False
    while args:
        a = args.pop(0)
        if a == "--mode":
            mode = args.pop(0)
        elif a == "--seed":
            seed = int(args.pop(0))
        elif a == "--deliveries":
            deliveries = int(args.pop(0))
        elif a == "--set":
            use_set = True
        elif a == "--poke":   # more OT_POKE_AT_POLL entries (poll:addr=value,...), added to the row's
            more_pokes.append(args.pop(0))
        elif "=" in a:
            extra.append(a)
        else:
            levels.append(int(a))
    levels = levels or list(range(9))
    out_root = ROOT / ("build/play/thps1/set" if use_set else "build/play/thps1/boot")
    for k in levels:
        polls = deliveries // 2
        shots = ",".join(str(f) for f in (150, 400, 900, 1800, 2700, polls - 100))
        if use_set:
            env = ["OT_LEVEL_SET=thps1", *([f"OT_POKE_AT_POLL={','.join(more_pokes)}"] if more_pokes else [])]
            row = str(k)
        else:
            pokes = subprocess.run([PY, str(ROOT / "scripts/play/thps1/rows.py"), "pokes", str(k), "0"], capture_output=True, text=True, check=True).stdout.strip()
            env = [f"OT_POKE_AT_POLL={','.join([pokes, *more_pokes])}"]
            row = "0"
        cmd = [PY, str(ROOT / "scripts/play/qs/shots.py"), f"thps1-boot-{k}", row, mode, str(deliveries), shots, *keys_for(seed * 100 + k, polls),
               *env, "OT_RESOLVER_WATCH=004a7c50,004a8250", *extra]
        res = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=1500, check=False)
        src = ROOT / "build/play/qs" / f"thps1-boot-{k}"
        dst = out_root / str(k)
        if dst.exists():
            shutil.rmtree(dst)
        dst.mkdir(parents=True)
        for f in [src / "run.txt", *src.glob("*.png")]:
            if f.exists():
                shutil.copy2(f, dst / f.name)
        shutil.rmtree(src, ignore_errors=True)   # the recorder's per-frame files (~400 MB a run)
        text = (dst / "run.txt").read_text(errors="replace")
        kinds = collections.Counter(int(m, 16) for m in re.findall(r"watch: 004a7c50\(\w+, (\w+),", text))
        bad = text.count("Bad powerup type")
        asserts = collections.Counter(l.split("ASSERT", 1)[1].strip()[:90] for l in text.splitlines() if "ASSERT" in l and "Bad powerup" not in l)
        session = next((l for l in text.splitlines() if l.startswith("session:") and "polls" in l), "")
        stop = next((l for l in res.stdout.splitlines() if l.startswith("finished=")), res.stdout[-200:])
        print(f"{k} {NAMES[k]:17} {stop[:120]} | {session} | kinds {dict(sorted(kinds.items()))} | bad {bad} | other asserts {dict(asserts)}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
