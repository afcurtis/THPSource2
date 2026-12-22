"""A career save with known gaps, headless: .tools/venv/bin/python scripts/play/qs/gap_save.py NAME [OLD.SAV]

PLAY's career through the real menus: School II, the skater swept through LEAP OF FAITH and DROP OUT ROOF GAP by pokes of its position, Level Select, the Hangar,
sweeps through CHOPPER HOP's and ROLLIN GAP's places (which complete depends on how it bounces: ROLLIN GAP and WINGTIP HANGTIME, 2026-12-22), Save Career.
Prints each gap completed (Career's complete_gap, 0x00414c50, with its name from the game's table), the "new gap" lines, and the save's gap words. The saves and
stats.tsv are in build/play/qs/NAME/saves; OLD.SAV is copied there first (a gap in it must not be new). About a minute.
"""
from __future__ import annotations

import re
import shutil
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(ROOT), str(ROOT / "scripts/play/thps34"), str(ROOT / "scripts/play/retail")]
from gap_totals import load
from gaps4 import boxes
from goals4 import Level

from tony import standalone_boot as sb
from tony import standalone_warehouse as sw

DATA = ROOT / "build/assets/all-pkr/files/data"
SCHOOL, HANGAR = 0x054C0D14, 0x054C4158   # the skater object's address on each level in this run (0x0056a960; printed when it differs)
IMAGE_GAPS = 0x200 + 0x17D4   # career_saves.hpp


def gap_places(base: str) -> dict[int, tuple]:
    """Gap id -> the boxes of the first trigger that opens it and of the one that closes it."""
    level, places = Level(DATA / f"{base}_T.TRG"), boxes(DATA / f"{base}.PSX")
    out: dict[int, tuple] = {}
    for node in level.nodes:
        if node.node_type != 6:
            continue
        own = struct.unpack_from("<I", level.data, (node.offset + 4 + 2 * len(level.links(node.index)) + 3) & ~3)[0]
        for at in range(node.offset + 8, node.offset + node.size - 7, 2):
            if level.u16(at) == 0xC9:
                other, gap = struct.unpack_from("<IH", level.data, (at + 5) & ~3)
                if own in places and other in places:
                    out.setdefault(gap, (places[own][0], places[other][0]))
    return out


def path(pair: tuple, up: float) -> list[list[int]]:
    """From 200 units before the first box's middle to 200 past the second's, 40 a step, `up` of the way down each box."""
    ends = [[(low[0] + high[0]) // 2, int(low[1] + (high[1] - low[1]) * up), (low[2] + high[2]) // 2] for low, high in pair]
    delta = [b - a for a, b in zip(*ends, strict=True)]
    length = max(1, int(sum(d * d for d in delta) ** 0.5))
    return [[int(ends[0][i] + delta[i] / length * (40 * j - 200)) for i in range(3)] for j in range((length + 400) // 40 + 2)]


def main() -> int:
    if len(sys.argv) not in (2, 3):
        print(__doc__)
        return 2
    out = ROOT / "build/play/qs" / sys.argv[1]
    saves = out / "saves"
    shutil.rmtree(saves, ignore_errors=True)
    saves.mkdir(parents=True)
    if len(sys.argv) == 3:
        shutil.copy2(sys.argv[2], saves / "OLD.SAV")
    pokes: list[str] = []

    def sweep(at: int, skater: int, points: list[list[int]], step: int = 1) -> None:
        held = [[points[0][0], points[0][1] - 3 * h, points[0][2]] for h in range(6)]   # in the air first
        for poll, point in [(at + h, p) for h, p in enumerate(held)] + [(at + 6 + j * step, p) for j, p in enumerate(points)]:
            pokes.extend(f"{poll}:{skater + 8 + 4 * i:08x}={(v << 12) & 0xFFFFFFFF:#x}" for i, v in enumerate(point))

    school, hangar = gap_places("SKSL2"), gap_places("SKHAN")
    leap = path(school[3300], 0.1)
    sweep(2650, SCHOOL, leap)
    sweep(2650 + 127 + len(leap), SCHOOL, path(school[3302], 0.1))
    for i in range(4):
        sweep(4400 + i * 430, HANGAR, path(hangar[2705], 0.1))
        sweep(4630 + i * 447, HANGAR, path(hangar[2703], 0.5), 2)
    keys = [(500 + 100 * i, "enter") for i in range(4)] + [(840, "right"), (900, "enter"), (1000, "enter"), (1100, "enter")]
    keys += [(p, "enter") for p in (1400, 1700, 2000, 2300)]
    keys += [(3000, "esc"), (3080, "down"), (3120, "down"), (3160, "down"), (3210, "enter"), (3350, "enter")]   # End Run, its statistics
    keys += [(3450, "down"), (3490, "down"), (3550, "enter"), (3700, "left"), (3770, "enter"), (3870, "enter"), (4000, "enter")]   # Level Select, the Hangar
    keys += [(6220, "esc"), (6300, "down"), (6340, "down"), (6380, "down"), (6430, "enter"), (6570, "enter")]
    keys += [(6670 + 40 * i, "down") for i in range(5)] + [(6890, "enter"), (7070, "enter"), (7220, "enter"), (7370, "enter")]   # Save Career, Yes, the slot, the name
    document = {"name": sys.argv[1], "deliveries": 2 * 7570, "every": 2, "keys": [{"poll": p, "key": k, "hold": 2 if 1400 <= p <= 2300 else 5} for p, k in keys], "masks": []}
    sb.set_arch("64")
    _, text = sb.run_standalone(f"gapsave-{sys.argv[1]}", document, extra={
        "OT_UNLOCK": "levels", "OPENTONY_SAVES_DIR": sw._wine_z_path(saves), "OT_STATS_FILE": sw._wine_z_path(saves / "stats.tsv"), "OT_NEW_GAP": "1",
        "OT_POKE_AT_POLL": ",".join(pokes), "OT_RESOLVER_WATCH": "00414c50", "OT_WATCH_WORDS": "0056a960"})
    (out / "run.txt").write_text(text)
    read = load(ROOT / "build/static/thawk2_static.img")
    for line in text.splitlines():
        done = re.search(r"watch: 00414c50\((\w+)\).*\[poll (\d+)\]", line)
        if done:
            print(f"poll {done.group(2)}: completed {read(int(done.group(1), 16) + 8, 36).split(bytes(1))[0].decode('latin-1')}")
        elif line.startswith("options: stats:") or "0056a960" in line or "FATAL" in line or "CRASH" in line:
            print(line[:200])
    for save in sorted(saves.glob("*.SAV")):
        words = struct.unpack_from("<30I", save.read_bytes(), IMAGE_GAPS)
        print(save.name, {level: [f"{w:#x}" for w in words[3 * level : 3 * level + 3]] for level in range(10) if any(words[3 * level : 3 * level + 3])})
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
