"""THPS1 goals awarded in a career (game mode 1) in the 64-bit standalone: PARTYMOD's row over row 0 at poll 0, PLAY's career through the real menus to the
first level (row 0), then the skater put on each S-K-A-T-E letter, the tape and each count-goal script object (TRG type 1, object 0xcb, opcode 0x42c0) by pokes
of its position (skater 0x0056a960 +0x08, Q12), one every 90 polls. A pickup is taken by the line from the skater's last place to its new one, and a place
with no floor under it is put back by the floor recovery, so a pickup in the air is not always reached. A count object is swept through (a box breaks on some
passes only: 1 to 3 of Warehouse's 5 in the runs of 2026-12-11); before the first one the skater's count (+0x299c) is set to 4, so the next one counted must
give goal type 4. Career_GiveGoalType, Career_GiveGoal and the HUD's letter, tape and collectible calls are watched.

    .tools/venv/bin/python scripts/play/thps1/goals.py K [K ...]       # K: 0..8 as in rows.py (goal levels 0, 1, 2, 4, 5, 7)

SET=1 (Warehouse, K 0, alone: PLAY's career starts row 0) runs it in the THPS1 set (OT_LEVEL_SET=thps1, no row pokes) and watches skater 0's goal word of row 0 (career record 0x00568a6c +0x0c): with the five
goals got, Career_CheckClear gives the sixth, "100% Goals" (bit 5, 0x20; career.cpp, 2026-12-13).
GAP=N: N polls between two items, not 90: a far item's own part of the level is hidden until the skater has been there a while (the sweep comes 60 polls after the first place then).
ABOVE=Y: before each item the skater is put high over it (Y, as -9000) and comes straight down: a line to the item itself that meets a wall is refused and he stays where he was.
START=ADDRESS,POLL: the skater as an earlier run of the same set-up printed it: one run, not two. SWEEP=1: the skater goes through each letter and the tape too, along x and then z, for the ones a single place misses.
DC=1: on the Dreamcast disc's level files (dreamcastTHPS1.md D4), from the import kept in build/dc/imported/America.

Two runs a level (same boot, same heap): the skater's address and the first poll it exists, then the moves. Warehouse (0) reaches every item (2026-12-11).
Prints the item list, the award lines and a verdict; build/play/thps1/goals/K/run.txt.
"""
from __future__ import annotations

import os
import re
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tony import standalone_boot as sb
from tony.assets import TrgArchive
from tony.hooks import _wine_z_path

sb.set_arch("64")
TRG = {0: "SKWARE", 1: "SKSCHL", 2: "SKMALL", 3: "SKVANS", 4: "SKDOWN", 5: "SKJAM", 6: "SKBURN", 7: "SKSF", 8: "SKROS"}
KIND = {4: "S", 5: "K", 6: "A", 10: "T", 15: "E", 16: "tape"}
SKATER = 0x0056A960
WATCH = "00414570,004142e0,0048d7c0,0048d830,0048d8a0"


def items(k: int) -> list[tuple[str, int, int, int]]:
    path = ROOT / f"build/assets/all-pkr/files/data/{TRG[k]}_T.TRG"
    trg, data = TrgArchive.read(path), path.read_bytes()
    out = []
    for n in trg.nodes:
        o = n.offset
        if n.node_type == 5 and data[o + 2] in KIND:
            at = (o + 2 * struct.unpack_from("<H", data, o + 4)[0] + 9) & ~3
            out.append((KIND[data[o + 2]], *struct.unpack_from("<iii", data, at)))
        elif n.node_type == 1 and struct.unpack_from("<H", data, o + 2)[0] == 0xCB and b"\xc0\x42" in data[o : o + n.size]:
            at = o + 2 * struct.unpack_from("<H", data, o + 6)[0] + 8
            while data[at] != 0xFF:
                at += 1
            at = (at + 4) & ~3
            out.append((f"count#{n.index}", *struct.unpack_from("<iii", data, at)))
    return out


def career_keys() -> list[dict]:
    keys = [{"poll": 500 + 100 * i, "key": "enter", "hold": 5} for i in range(5)]
    keys += [{"poll": 1000, "key": "enter", "hold": 5}, {"poll": 1100, "key": "enter", "hold": 5}]
    keys += [{"poll": p, "key": "enter", "hold": 2} for p in range(1400, 2600, 300)]
    return keys


def run(name: str, deliveries: int, env: dict) -> str:
    document = {"name": name, "deliveries": deliveries, "every": 2, "keys": career_keys(), "masks": []}
    _, text = sb.run_standalone(f"thps1-{name}", document, extra={"OT_UNLOCK": "levels", **env})
    return text


def main() -> int:
    python = str(ROOT / ".tools/venv/bin/python")
    for k in [int(a) for a in sys.argv[1:]] or [0, 1, 2, 4, 5, 7]:
        in_set = os.environ.get("SET") == "1"
        pokes = "" if in_set else \
            subprocess.run([python, str(ROOT / "scripts/play/thps1/rows.py"), "pokes", str(k), "0"], capture_output=True, text=True, check=True).stdout.strip()
        set_env = {"OT_LEVEL_SET": "thps1"} if in_set else {}
        if os.environ.get("DC") == "1":
            set_env.update({"OT_IMPORT_DIR": _wine_z_path(ROOT / "build/dc/imported/America"), "OT_PARK_UNLIMITED": "1", "OT_FILES_LOG": "1"})
        if k == 7 and not in_set:
            pokes += ",0:00524e60=0x61765f63,0:00524e64=0x6e"   # Streets: the bus's model c_bus -> c_van (boot.py)
        gap = int(os.environ.get("GAP", "90"))
        given = os.environ.get("START", "")
        first = f"watch poll {given.split(',')[1]}: 0056a960 0 -> {given.split(',')[0]}" if given else run(f"goals{k}a", 2400, {**set_env, "OT_POKE_AT_POLL": pokes, "OT_WATCH_WORDS": f"{SKATER:08x},00561c74"})
        seen = [(int(p), int(v, 16)) for p, v in re.findall(r"watch poll (\d+): 0056a960 \w+ -> (\w+)", first)]
        live = [(p, v) for p, v in seen if v != 0]
        mode = re.findall(r"watch poll \d+: 00561c74 \w+ -> (\w+)", first)
        if not live:
            print(f"{k}: no skater (modes {mode})\n" + "\n".join(l for l in first.splitlines() if "Launch" in l or "FATAL" in l or "CRASH" in l))
            continue
        start, skater = live[-1]
        lst = items(k)
        tele = []
        counted = False
        at = start + 200
        order = []
        for name, x, y, z in lst:
            # a pickup: the skater put a little above it (y is down) for one poll; the pickup is taken by the line from the skater's last place to the new one
            # (world_skater_effects.cpp, M3dColij_LineToSphere), and a place with no floor under it is put back by the floor recovery, so a floating pickup is not
            # always reached. A count object: swept through along x and then z, a step every two polls (a box breaks on some passes only).
            around = [(x + d, y, z) for d in range(-240, 241, 80)] + [(x, y, z + d) for d in range(-240, 241, 80)] if os.environ.get("SWEEP") == "1" else []
            path = [(x, y - 40, z), *around] if not name.startswith("count") else \
                [(x + d, y - 20, z) for d in range(-240, 241, 40)] + [(x, y - 20, z + d) for d in range(-240, 241, 40)]
            if "ABOVE" in os.environ:
                path = [(x, int(os.environ["ABOVE"]), z), *path]
            if name.startswith("count") and not counted:
                tele.append(f"{at - 10}:{skater + 0x299c:08x}=0x4")   # the count at 4: the next object counted gives goal type 4 (Panel_CollectibleCounted)
                counted = True
            for j, place in enumerate(path if gap == 90 else [*path[:2], *[None] * 30, *path[1:]]):
                if place is None:
                    continue
                px, py, pz = place
                for i, v in enumerate((px << 12, py << 12, pz << 12)):
                    tele.append(f"{at + 2 * j}:{skater + 8 + 4 * i:08x}={v & 0xFFFFFFFF:#x}")
            order.append((at, name))
            at += gap
        if in_set:   # the two score goals: the run's score (skater +0x16c, standalone_stats.cpp kSkaterScore) past Pro's, checked by Panel::display as it goes up
            for j, score in enumerate((10000, 40000)):
                tele.append(f"{at + 30 * j}:{skater + 0x16c:08x}={score:#x}")
            order.append((at, "score"))
            at += 90
        print(f"   (OT_POKE_AT_POLL is {len(pokes) + len(','.join(tele))} characters)")
        text = run(f"goals{k}b", 2 * (at + 200), {**set_env, "OT_POKE_AT_POLL": ",".join(([pokes] if pokes else []) + tele), "OT_RESOLVER_WATCH": WATCH,
                                                          "OT_WATCH_WORDS": "00561c74" + (",00568a78" if in_set else "") + (f",{skater + 8:08x},{skater + 0x10:08x}" if os.environ.get("TRACE") else "")})
        d = ROOT / f"build/play/thps1/goals/{k}"
        d.mkdir(parents=True, exist_ok=True)
        (d / "run.txt").write_text(text)
        print(f"== {k} {TRG[k]}: mode words {mode}, skater {skater:08x} from poll {start}; items {[(n, x, y, z) for n, x, y, z in lst]}")
        polls = dict(order)
        for line in text.splitlines():
            m = re.search(r"watch: (\w+)\((.*?)\).*\[poll (\d+)\]", line)
            if m:
                p = int(m.group(3))
                near = max((q for q in polls if q <= p), default=None)
                print(f"   poll {p} after {polls.get(near, '-')}: {m.group(1)}({m.group(2)})")
            elif "watch poll" in line and "00568a78" in line:
                print("   goal word: " + line.strip()[:120])
            elif "CRASH" in line or "FATAL" in line:
                print("   " + line[:200])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
