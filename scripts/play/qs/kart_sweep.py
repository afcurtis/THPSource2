"""The golf cart driven over every level by random and wall-seeking input (plans golfcart.md C3): python scripts/play/qs/kart_sweep.py [SET:ROW ...] [--minutes 3] [--seed 1] [--jobs 4]

SET is thps1, thps2, thps3 or thps4 (the last two from the launcher import build/thps4-import, or --import DIR); without levels all of them. Each run: straight at whatever is ahead, turns,
handbrake, boost, hops, the stick in the air, reverse, and the reset button now and then, as a player who wants out would press. A line a level: the stop, rescues (the safety net), rightings,
the longest fall, the longest time in one place although the script tried to leave, the top speed, the place where it stayed longest. build/play/qs/kart-sweep-SET-ROW/."""

import os
import random
import re
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(os.path.expanduser("~/THPSource2"))
ROWS = {"thps2": range(13), "thps1": range(9), "thps3": range(9), "thps4": range(8)}
LINE = re.compile(r"^ride: (\d+) at (\S+) (\S+) (\S+) mph (\S+) forward (\S+) front \S+ \S+ \S+ up (\S+) wheels (\d) steer \S+ boost \S+ air (\S+) right (\d+) rescue (\d+)")


def option(name, default):
    if name in sys.argv:
        at = sys.argv.index(name)
        value = sys.argv[at + 1]
        del sys.argv[at : at + 2]
        return value
    return default


def script(seed, polls):
    """Input by poll for kart.py: pieces of 1/2 to 3 s; every third or so gets out of wherever it is."""
    rng, out, at, since, pieces = random.Random(seed), [], 80, 0, 0
    held = {}

    def put(control, value):
        if held.get(control, 0) != value:
            out.append(f"{at}:{control}:{value}")
            held[control] = value

    while at < polls - 60:
        for control in ("gas", "brake", "steer", "pitch", "hand", "boost", "hop", "reset"):
            put(control, 0)
        at += 4
        kind = rng.choice(["ahead", "ahead", "ahead", "turn", "turn", "boost", "slide", "hop", "air", "back", "back", "reset"])
        since = 0 if kind == "back" else since + 1
        if since == 3:   # (never long without a try to leave)
            kind, since = "back", 0
        pieces += 1
        if pieces % 7 == 0:
            kind = "reset"
        steer = round(rng.uniform(-1, 1), 2)
        length = rng.randrange(40, 180)
        if kind == "back":
            put("brake", 1)
            put("steer", steer)
            length = rng.randrange(90, 170)
        else:
            put("gas", 1 if rng.random() < 0.8 else round(rng.uniform(0.2, 1), 2))
            if kind == "turn":
                put("steer", steer)
            elif kind == "boost":
                put("boost", 1)
                put("steer", round(steer * 0.2, 2))
            elif kind == "slide":
                put("steer", steer)
                put("hand", 1)
                length = rng.randrange(30, 90)
            elif kind == "hop":
                put("hop", 1)
            elif kind == "air":
                put("hop", 1)
                put("pitch", rng.choice([-1, 1]))
                put("steer", rng.choice([0, 0, -1, 1]))
            elif kind == "reset":
                put("reset", 1)
                length = 60
        at += length
    return out


def drive(job):
    number, name, row, seed, polls, imported = job
    time.sleep(2.5 * (number % 4) if number < 4 else random.random() * 2)
    env = [f"OT_LEVEL_SET={name}"] if name != "thps2" else []
    if name in ("thps3", "thps4"):
        env.append(f"OT_IMPORT_DIR=Z:{imported}")
    run = f"sweep-{name}-{row}"
    command = [sys.executable, str(ROOT / "scripts/play/qs/kart.py"), run, str(row), str(polls), *script(seed * 1000 + 100 * list(ROWS).index(name) + row, polls), "--every", "100000", *env]
    for _ in range(3):
        done = subprocess.run(command, capture_output=True, text=True, check=False)
        if "ride lines=0" not in done.stdout and done.returncode == 0:
            break
        time.sleep(3)
    return report(name, row, done.stdout)


def report(name, row, output):
    text = (ROOT / f"build/play/qs/kart-sweep-{name}-{row}/run.txt").read_text(errors="replace")
    rides = [m for m in map(LINE.match, text.splitlines()) if m]
    if not rides:
        return f"{name} {row}: NO RIDE {output[-300:]}"
    places = [tuple(float(v) for v in m.group(2, 3, 4)) for m in rides]
    fall = max(float(m.group(9)) for m in rides)
    fast = max(float(m.group(5)) for m in rides)
    # the longest stay within 150 units (the script leaves, or tries to, every few seconds)
    longest, where, first = 0, places[0], 0
    for k, p in enumerate(places):
        if sum((a - b) ** 2 for a, b in zip(p, places[first])) > 150**2:
            if k - first > longest:
                longest, where = k - first, places[first]
            first = k
    if len(places) - first > longest:
        longest, where = len(places) - first, places[first]
    stop = next((line for line in text.splitlines() if "FATAL" in line or line.startswith("CRASH")), "ok")
    return (f"{name} {row}: {stop[:160]} | {len(rides) / 30:.0f} s, rescues {rides[-1].group(11)}, rightings {rides[-1].group(10)}, longest fall {fall:.1f} s, "
            f"longest stay {longest / 30:.1f} s at {where[0]:.0f},{where[1]:.0f},{where[2]:.0f}, top {fast:.0f} mph")


def main():
    minutes, seed, jobs = float(option("--minutes", "3")), int(option("--seed", "1")), int(option("--jobs", "4"))
    imported = Path(option("--import", str(ROOT / "build/thps4-import"))).resolve()
    levels = [(a.split(":")[0], int(a.split(":")[1])) for a in sys.argv[1:]] or [(s, r) for s, rows in ROWS.items() for r in rows]
    work = [(n, s, r, seed, int(minutes * 1800), imported) for n, (s, r) in enumerate(levels)]
    with ThreadPoolExecutor(jobs) as pool:
        for line in pool.map(drive, work):
            print(line, flush=True)


if __name__ == "__main__":
    main()
