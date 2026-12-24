"""THPS4's own career, played headless (plans THPS4career.md F3, F4): OT_THPS4_CAREER=1 on level K of the THPS4 set, steps by poll, a frame at each `shot`.

    .tools/venv/bin/python scripts/play/thps34/career4.py K [--import DIR] [--name NAME] STEP [STEP ...] [VAR=value ...]

STEPS, in order, from the poll the skater is there (+ the opening's 60):
    wait:N            N polls
    icon:ROW[:UP]     the skater put on that goal's icon (UP units above it, default 40)
    kind:K[:N]        ... on the N-th power-up of kind K (hex) of the TRG (letters 4 5 6 a f, COMBO 1 2 3 7 2, tape 10/12)
    links:ROW[:N]     ... on the N-th power-up the goal's start makes (its icon's links)
    to:X,Y,Z          ... there (gaps4.py K prints where a level's gaps, teleports and resets are)
    push:X,Y,Z        its velocity, the raw words (a push along the ground is about 60000)
    ride:DX,DZ[:V[:UP]]   turned that way (its orientation too) and moving at V (default 60000), UP of it upwards
    still             its velocity to 0
    turn:YAW          its heading word (+0x16)
    key:CODE[+CODE][:HOLD]   DirectInput codes or names, HOLD polls (default 4). GRAB is numpad 6, 0x4d; the arrows 0xc8 0xd0 0xcb 0xcd, Escape 0x01, enter
    hold:CODE[+CODE]:N   the same without waiting for it: the next steps run while the keys are down
    score:N           the score word (+0x16c)
    poke:ADDR=VALUE   a word of the game's memory (hex both)
    special           the special meter full
    bar:N             the balance of a grind or a manual held in the middle for N polls, without waiting
    bail              the trick panel's fall count one up
    clock:N           a longer wait: N seconds of play (30 polls each)
    shot[:TAG]        a frame
    trace             from here to the end the skater's place, state (+0x30b8), speed and trick stack, a line a poll they change at (in run.txt and printed)

Writes build/play/thps34/career4/NAME/{run.txt,NN_tag.png}; prints the thps4: lines, the asserts and the stop. Two runs (the same boot, the same heap): the
skater's address, then the steps. DIR (the folder holding THPS4/): default build/thps4-import.
OT_THPS4_GOT=8020 (hex bits) has rows 5 and 15 got from the start, for goals behind others.
OT_THPS4_TOTAL=100[,1]: so many goals got on the other levels [and a pro's among them], for the pros' rows; OT_THPS4_ITEMS=1f (hex bits): the level's items taken.
OT_LEVEL_SET=thps3 OT_THPS4_CAREER=0: THPS3's level K (kind:1a:N its stat points, kind:18 its deck). OT_LEVEL_SET=thps1: THPS1's (OT_QUICK_MODE=speedrun
OT_PARK_UNLIMITED=1 --import build/dc/imported/America: its Dreamcast disc's letters; with OT_PSX_TEXTURES=1 the game's own).
A big `to:` right after a goal's start may be undone by the level (a wall between, the goal's area): wait, or go in two steps.
"""
from __future__ import annotations

import math
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from goals4 import Level

from tony import sdl3
from tony import standalone_boot as sb
from tony import standalone_warehouse as sw
from tony.hal import video

sb.set_arch("64")
SKATER = 0x0056A960
BASES3 = ["aafoun", "aala", "aario", "aaburb", "aaair", "aaskil", "aacana", "aajap", "aadnhl"]
BASES1 = ["SKWARE", "SKSCHL", "SKMALL", "SKVANS", "SKDOWN", "SKJAM", "SKBURN", "SKSF", "SKROS"]
BASES = ["a1col", "a2sfp", "a3alc", "a5und", "a6shp", "a7kon", "a8lon", "a9xxx"]   # level_set.cpp's rows
ICONS = (0x11, 0x15, 0x16, 0x17)
TRACED = (0x8, 0xC, 0x10, 0x4C, 0x50, 0x54, 0x30B8, 0x2858, 0x306C)


def run(name: str, deliveries: int, keys: list[dict], env: dict) -> str:
    orig = sb.subprocess.run
    sb.subprocess.run = lambda cmd, **kw: orig(["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24", *cmd], **kw)
    try:
        return sb.run_standalone(name, {"name": name, "deliveries": deliveries, "every": 2, "keys": keys, "masks": []}, extra=env)[1]
    finally:
        sb.subprocess.run = orig


def trace(text: str, skater: int, first: int) -> None:
    now, poll = dict.fromkeys(TRACED, 0), -1

    def line() -> str:
        x, y, z, vx, vy, vz, state, stack, spins = (v - (1 << 32) if v >> 31 else v for v in now.values())
        return f"   {poll}: {x >> 12},{y >> 12},{z >> 12} state {state} speed {vx},{vy},{vz} stack {stack} spins {spins}"

    for m in re.finditer(r"watch poll (\d+): (\w+) \w+ -> (\w+)|^(thps4:.*)$", text, re.MULTILINE):
        if m[4]:
            if poll >= first:
                print(line() + "\n   " + m[4])
            continue
        if int(m[1]) != poll:
            if poll >= first:
                print(line())
            poll = int(m[1])
        now[int(m[2], 16) - skater] = int(m[3], 16)


def main() -> int:
    args, steps, extra = sys.argv[1:], [], {}
    imported, name, row = ROOT / "build/thps4-import", "", None
    while args:
        a = args.pop(0)
        if a == "--import":
            imported = Path(args.pop(0)).resolve()
        elif a == "--name":
            name = args.pop(0)
        elif "=" in a and not a.startswith("poke:"):
            extra[a.split("=", 1)[0]] = a.split("=", 1)[1]
        elif row is None:
            row = int(a)
        else:
            steps.append(a)
    if row is None:
        print(__doc__)
        return 2
    name = name or f"level{row}"
    out = ROOT / "build/play/thps34/career4" / name
    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob("*"):
        old.unlink()
    env = {"OT_QUICK_START": f"{row},0", "OT_QUICK_MODE": "career", "OT_THPS4_CAREER": "1", "OT_LEVEL_SET": "thps4", "OT_IMPORT_DIR": sw._wine_z_path(imported),
           "OT_VIDEO_DIR": sw._wine_z_path(out), "OT_VIDEO_SDL": sw._wine_z_path(sdl3.dll_path("x64").parent) + "\\", **extra}
    first = run(f"thps4-career-{name}-a", 1400, [], {**env, "OT_VIDEO_SHOTS": "1", "OT_WATCH_WORDS": f"{SKATER:08x},00561c74"})
    live = [(int(p), int(v, 16)) for p, v in re.findall(r"watch poll (\d+): 0056a960 \w+ -> (\w+)", first) if int(v, 16) != 0]
    if not live:
        (out / "run.txt").write_text(first)
        print("no skater\n" + "\n".join(line for line in first.splitlines() if re.search(r"level set|FATAL|CRASH|thps4|ASSERT|options:", line)))
        return 1
    start, skater = live[-1]
    level = Level(ROOT / f"build/assets/all-pkr/files/data/{BASES1[row]}_T.TRG" if env["OT_LEVEL_SET"] == "thps1" else imported / (f"THPS3/{BASES3[row]}_t.trg" if env["OT_LEVEL_SET"] == "thps3" else f"THPS4/{BASES[row]}_t.trg"))
    powerups = [(n.index, *level.powerup(n.index)) for n in level.nodes if n.node_type == 5]
    at, pokes, keys, shots, traced = start + 60, [], [], [], 0

    def poke(offset: int, value: int) -> None:
        pokes.append(f"{at}:{skater + offset:08x}={value & 0xFFFFFFFF:#x}")

    def put(position: tuple[int, int, int], up: int) -> None:
        for i, v in enumerate((position[0], position[1] - up, position[2])):
            poke(8 + 4 * i, v << 12)
            poke(0x4C + 4 * i, 0)

    def made_by(node: int, depth: int = 0) -> list[tuple[int, int, int]]:
        found = []
        for link in level.links(node):
            if level.nodes[link].node_type == 5:
                found.append(level.powerup(link)[1])
            elif depth < 2:
                found += made_by(link, depth + 1)
        return found

    for step in steps:
        what, _, rest = step.partition(":")
        parts = rest.split(":") if rest else []
        if what == "wait":
            at += int(parts[0])
            continue
        if what == "clock":
            at += 30 * int(parts[0])
            continue
        if what == "shot":
            shots.append((at + 4 - start,   # (the pictures begin about where the skater does: the load has polls but no frames)
                          parts[0] if parts else "shot"))
            at += 8
            continue
        if what == "hold":
            keys += [{"poll": at, "key": int(k, 0) if k[0].isdigit() else k, "hold": int(parts[1])} for k in parts[0].split("+")]
            continue
        if what == "trace":
            traced = at
            continue
        if what == "icon":
            node, position = next((n, p) for n, k, p, last in powerups if k in ICONS and last == int(parts[0]))
            put(position, int(parts[1]) if len(parts) > 1 else 40)
        elif what == "kind":
            put([p for _, k, p, _ in powerups if k == int(parts[0], 16)][int(parts[1]) if len(parts) > 1 else 0], 40)
        elif what == "links":
            node = next(n for n, k, _, last in powerups if k in ICONS and last == int(parts[0]))
            put(made_by(node)[int(parts[1]) if len(parts) > 1 else 0], 40)
        elif what == "to":
            x, y, z = (int(v) for v in parts[0].split(","))
            put((x, y, z), 0)
        elif what == "push":
            for i, v in enumerate(parts[0].split(",")):
                poke(0x4C + 4 * i, int(v))
        elif what == "ride":
            dx, dz = (float(v) for v in parts[0].split(","))
            length = math.hypot(dx, dz)
            dx, dz = dx / length, dz / length
            speed = int(parts[1]) if len(parts) > 1 else 60000
            cells = [-dz, 0, -dx, 0, -1, 0, dx, 0, -dz, 0]   # rows of (left, up, backward), then the padding
            packed = struct.unpack("<5I", struct.pack("<10h", *(round(4096 * c) for c in cells)))
            for i, value in enumerate(packed):
                poke(0x2E58 + 4 * i, value)
            for i, v in enumerate((dx * speed, -int(parts[2]) if len(parts) > 2 else 0, dz * speed)):
                poke(0x4C + 4 * i, round(v))
        elif what == "still":
            for i in range(3):
                poke(0x4C + 4 * i, 0)
        elif what == "turn":
            poke(0x14, int(parts[0], 0) << 16)
        elif what == "score":
            poke(0x16C, int(parts[0]))
        elif what == "special":
            poke(0x2F70, 0x2EE000)
        elif what == "bar":
            pokes += [f"{p}:{skater + word:08x}=0x0" for p in range(at, at + int(parts[0])) for word in (0x2EF0, 0x2F14, 0x2F18)]
            continue
        elif what == "poke":
            pokes.append(f"{at}:{rest}")
        elif what == "bail":
            poke(0x174, int(parts[0]) if parts else 1)
        elif what == "key":
            hold = int(parts[1]) if len(parts) > 1 else 4
            keys += [{"poll": at, "key": int(k, 0) if k[0].isdigit() else k, "hold": hold} for k in parts[0].split("+")]
            at += hold
        else:
            print(f"unknown step {step}")
            return 2
        at += 2
    if traced:
        env["OT_WATCH_WORDS"] = ",".join(f"{skater + k:08x}" for k in TRACED)
    text = run(f"thps4-career-{name}-b", 2 * (at + 60), keys, {**env, "OT_POKE_AT_POLL": ",".join(pokes), "OT_VIDEO_SHOTS": ",".join(str(f) for f, _ in shots) or "1"})
    (out / "run.txt").write_text(text)
    tags = {f: f"{k:02d}_{tag}" for k, (f, tag) in enumerate(shots)}
    for path in sorted(out.glob("frame_*.ottx")):
        image = video.read_image(path)
        frame = int(re.search(r"\d+", path.stem).group())
        video.write_png(out / f"{tags.get(frame, path.stem)}.png", image.width, image.height, image.rgba())
        path.unlink()
    for path in out.glob("frame_*.otvh"):
        path.unlink()
    print(f"skater {skater:08x} from poll {start}; steps end at poll {at}")
    if traced:
        trace(text, skater, traced)
    for line in text.splitlines():
        if not traced and line.startswith("thps4:") or re.search(r"FATAL|CRASH|ASSERT|level set:", line):
            print("   " + line[:200])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
