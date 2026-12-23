"""Every goal of a THPS4 level in one career run (plans THPS4career.md F8): each icon asked and started in the order the goals open, then got, headless through career4.py.

    .tools/venv/bin/python scripts/play/thps34/sweep4.py K [--only ROW,ROW] [--runs N] [--rides FILE] [--import DIR] [VAR=value ...]

By type: a score, a combo score and HORSE by the skater's score word (the panel's own banking is not ridden), the letters, a goal's items, the tape, the decks, tracks
and stat points by standing the skater on each, a contest by three END HEATs. The goals of a place (gaps, tricks over them, counts, lips, grinds) need a ride:
FILE (default build/play/thps34/rides4.txt) has a line each, "LEVEL ROW STEPS..." in career4.py's steps; `hit:X,Y,Z` there runs at a place from four sides.
A goal with no ride is started and ended from the pause menu; so is one its ride did not get, in a run of its own (up to --runs, 6: the goals after it wait for that). The pros' rows are opened with OT_THPS4_TOTAL=100,1. Rows behind others open as those are got; what a
row still needs and did not get is lent (OT_THPS4_GOT) when --only leaves it out. A whole level can take longer than a run may (15 minutes) with others beside it: --only runs of one level may go side by side.
Prints a line a goal: started, got, or not.
"""
from __future__ import annotations

import re
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
FIRST_ROW = 4 + 7 * 21 + 1 + 8 * 7   # words before the rows (runtime/thps4_goals.cpp's layout)
SCORE, SKATE, GAP, COLLECT, COUNT, TRICK_GAP, TAPE, ALL, EMPTY, COMBO, GAPS, COMBO_SCORE, HORSE, LIPS, GRINDS, CONTEST = range(16)
START = "still wait:4 icon:{row}:60 wait:16 key:0x4d wait:12 key:0xc8:6 wait:30"
END = "key:0x01 wait:14 key:0xd0 wait:6 key:0xd0 wait:6 key:0x1c wait:30"   # CONTINUE, RETRY LAST GOAL, END CURRENT GOAL (a contest: END HEAT)


def goals(path: Path, level: int) -> list[dict]:
    data = path.read_bytes()
    out = []
    for row in range(28):
        w = struct.unpack_from("<12i", data, 4 * (FIRST_ROW + 12 * (28 * level + row)))
        out.append({"row": row, "type": w[0], "argument": w[1], "seconds": w[9], "skater": w[10], "needs": w[11]})
    return out


def hit(place: str) -> str:
    x, y, z = (int(v) for v in place.split(","))
    return " ".join(f"to:{x - 200 * dx},{y},{z - 200 * dz} ride:{dx},{dz} wait:7" for dx, dz in ((0, -1), (0, 1), (-1, 0), (1, 0)))


def steps(goal: dict, ride: str | None, items: int, lost: bool) -> str:
    text = attempt(goal, ride, items)
    return text if not lost else f"{text} clock:{goal['seconds'] + 3} wait:30" if goal["seconds"] <= 30 else f"{text} wait:90 {END}"


def attempt(goal: dict, ride: str | None, items: int) -> str:
    row, kind = goal["row"], goal["type"]
    start = START.format(row=row)
    if ride:
        return start + " " + " ".join(hit(s[4:]) if s.startswith("hit:") else s for s in ride.split() * 2) + " wait:30"   # (twice: the first ride after a goal's start often loses its speed)
    if kind in (SCORE, COMBO_SCORE):
        return start + " score:9000000 wait:20"
    if kind == HORSE:
        return start + " " + " ".join(f"score:{9000000 * k} wait:16" for k in range(1, 6))
    if kind == SKATE:
        return start + " " + " ".join(f"links:{row}:{k} wait:8" for k in range(5))
    if kind == COMBO:   # (in the air above its icon: the first letter needs a combo)
        return start + f" icon:{row}:1500 wait:4 " + " ".join(f"links:{row}:{k} wait:3" for k in range(5)) + " wait:20"
    if kind == COLLECT:
        return start + " " + " ".join(f"links:{row}:{k} wait:14" for k in range(items)) + " wait:30"
    if kind == CONTEST:
        heat = f"wait:4 key:0xc8:6 wait:16 score:9000000 wait:8 {END} key:0x4d wait:50 key:0x4d wait:50 "
        return start.replace("key:0xc8:6 wait:10", "") + " " + heat * 3
    return start + " " + END


def main() -> int:
    args, only, runs, rides, extra, imported, level = sys.argv[1:], None, 6, ROOT / "build/play/thps34/rides4.txt", [], ROOT / "build/thps4-import", None
    while args:
        a = args.pop(0)
        if a == "--only":
            only = [int(v) for v in args.pop(0).split(",")]
        elif a == "--rides":
            rides = Path(args.pop(0))
        elif a == "--runs":
            runs = int(args.pop(0))
        elif a == "--import":
            imported = Path(args.pop(0)).resolve()
        elif "=" in a:
            extra.append(a)
        else:
            level = int(a)
    if level is None:
        print(__doc__)
        return 2
    sys.path.insert(0, str(ROOT))
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from career4 import BASES, ICONS
    from goals4 import Level
    trg = Level(imported / f"THPS4/{BASES[level]}_t.trg")
    powerups = [(n.index, *trg.powerup(n.index)) for n in trg.nodes if n.node_type == 5]

    def made(row: int) -> int:   # the items a goal's start makes
        def under(node: int, depth: int) -> int:
            return sum(1 if trg.nodes[k].node_type == 5 else under(k, depth + 1) if depth < 2 else 0 for k in trg.links(node))
        return next((under(n, 0) for n, k, _, last in powerups if k in ICONS and last == row), 0)

    table = goals(imported / "THPS4/goals4.bin", level)
    known = {}
    for line in rides.read_text().splitlines() if rides.exists() else []:
        words = line.split(None, 2)
        if len(words) == 3 and words[0] == str(level):
            known[int(words[1])] = words[2]
    order, done, left = [], 0, [g for g in table if g["type"] not in (TAPE, ALL, EMPTY) and (only is None or g["row"] in only)]
    if only is not None:   # what they need and are not themselves
        for g in reversed(table):
            done |= g["needs"] if g["row"] in only or done >> g["row"] & 1 else 0
        done &= ~sum(1 << r for r in only)
        extra.append(f"OT_THPS4_GOT={done:x}")
    while left:
        ready = [g for g in left if g["needs"] & ~done == 0]
        if not ready:
            print("rows that never open:", [g["row"] for g in left])
            break
        order += ready
        done |= sum(1 << g["row"] for g in ready)
        left = [g for g in left if g not in ready]
    tail = ""
    if only is None:
        kinds: dict[int, int] = {}
        for _, kind, _, _ in powerups:
            if kind in (0x10, 0x12, 0x18, 0x19, 0x1A):
                tail += f" kind:{kind:x}:{kinds.get(kind, 0)} wait:12"
                kinds[kind] = kinds.get(kind, 0) + 1
    if not any(v.startswith("OT_THPS4_TOTAL=") for v in extra):
        extra.append("OT_THPS4_TOTAL=100,1")
    lost: set[int] = set()
    for _ in range(runs):
        todo = "wait:30 " + " ".join(steps(g, known.get(g["row"]), made(g["row"]), g["row"] in lost) for g in order) + tail
        command = [sys.executable, str(Path(__file__).with_name("career4.py")), str(level), "--import", str(imported), "--name", f"goals{level}" + ("" if only is None else f"_{only[0]}"), *extra, *todo.split(), "wait:300"]
        text = subprocess.run(command, capture_output=True, text=True, check=False).stdout
        started = {int(r) for r in re.findall(r"goal (\d+) [^\n]* started", text)}
        got = {int(r) for r in re.findall(r"goal (\d+) [^\n]* got \(", text)}
        stuck = next((g["row"] for g in order if g["row"] in started - got - lost and (g["row"] in known or g["type"] not in (GAP, COUNT, TRICK_GAP, GAPS, LIPS, GRINDS))), None)
        if stuck is None:
            break
        print(f"   row {stuck} started and not got: ended in the next run")
        lost.add(stuck)
    for g in table:
        if g["type"] != EMPTY and (only is None or g["row"] in only):
            row = g["row"]
            how = "its ride" if row in known else {SCORE: "score word", COMBO_SCORE: "score word", HORSE: "score word", CONTEST: "score word"}.get(g["type"], "its items")
            print(f"{level} {row:2} type {g['type']:2} {'started' if row in started else '-------'} {'got, ' + how if row in got else 'NOT GOT'}")
    print(f"level {level}: {len(started)} started, {len(got)} got")
    print("\n".join(line for line in text.splitlines() if re.search(r"FATAL|CRASH|ASSERT|ITEMS|no skater|without their", line)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
