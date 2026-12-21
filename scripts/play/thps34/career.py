"""THPS3's Foundry in a career run of the THPS3 set (plans THPS3goals.md G3): OT_LEVEL_SET=thps3 with the import (OT_IMPORT_DIR), PLAY's career through
the real menus to row 0 (Foundry, its goal rows from goals.bin), then the skater put on each S-K-A-T-E letter, the tape and swept through each count-goal
script object (TRG type 1, object 0xcb, opcode 0x42c0 N) by pokes of its position (skater 0x0056a960 +0x08, Q12), as thps1/goals.py does; before the
first object of count 0 (Valves Unjammed, five) its counter (the set's window, level_set.hpp kSetCounts) is put at 4. Then the score past 75,000.

    .tools/venv/bin/python scripts/play/thps34/career.py [IMPORT_DIR]   # default the test install's Data/Imported (THPS3/ in it)
    FRAMES=1 (a frame just after each move), TRACE=1 (watch the skater's x and z)

Watches Career_GiveGoal / GiveGoalType, the HUD's letter, tape and THPS2 collectible calls, row 0's goal word (record 0x00568a78) and the counters.
Two runs (same boot, same heap): the skater's address, then the moves. build/play/thps34/career/run.txt.
"""
from __future__ import annotations

import os
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tony import sdl3
from tony import standalone_boot as sb
from tony import standalone_warehouse as sw
from tony.assets import TrgArchive
from tony.hal import video

sb.set_arch("64")
SKATER = 0x0056A960
KIND = {4: "S", 5: "K", 6: "A", 10: "T", 15: "E", 16: "tape"}
WATCH = "00414570,004142e0,0048d7c0,0048d830,0048d8a0"
COUNTS = 0x7FF11000   # level_set.hpp kSetCounts: one word a goal row
MASK = 0x00568A78     # skater 0's career record +0x0c: row 0's goal word


def items(path: Path) -> list[tuple[str, int, int, int]]:
    trg, data = TrgArchive.read(path), path.read_bytes()
    out = []
    for n in trg.nodes:
        o = n.offset
        if n.node_type == 5 and data[o + 2] in KIND:
            at = (o + 2 * struct.unpack_from("<H", data, o + 4)[0] + 9) & ~3
            out.append((KIND[data[o + 2]], *struct.unpack_from("<iii", data, at)))
        elif n.node_type == 1 and struct.unpack_from("<H", data, o + 2)[0] == 0xCB and b"\xc0\x42" in data[o : o + n.size]:
            arg = struct.unpack_from("<H", data, data.find(b"\xc0\x42", o) + 2)[0]
            at = o + 2 * struct.unpack_from("<H", data, o + 6)[0] + 8
            while data[at] != 0xFF:
                at += 1
            at = (at + 4) & ~3
            out.append((f"count{arg}#{n.index}", *struct.unpack_from("<iii", data, at)))
    return out


def career_keys() -> list[dict]:
    keys = [{"poll": 500 + 100 * i, "key": "enter", "hold": 5} for i in range(5)]
    keys += [{"poll": 1000, "key": "enter", "hold": 5}, {"poll": 1100, "key": "enter", "hold": 5}]
    keys += [{"poll": p, "key": "enter", "hold": 2} for p in range(1400, 2600, 300)]
    return keys


def run(name: str, deliveries: int, env: dict, frames: list[int] | None = None) -> str:
    out = ROOT / "build/play/thps34/career"
    out.mkdir(parents=True, exist_ok=True)
    video_env = {}
    if frames:   # FRAMES=1: frames of the run (OT_VIDEO_SHOTS, under xvfb)
        for old in out.glob("frame_*"):
            old.unlink()
        video_env = {"OT_VIDEO_DIR": sw._wine_z_path(out), "OT_VIDEO_SDL": sw._wine_z_path(sdl3.dll_path("x64").parent) + "\\",
                     "OT_VIDEO_SHOTS": ",".join(str(f) for f in frames)}
    document = {"name": name, "deliveries": deliveries, "every": 2, "keys": career_keys(), "masks": []}
    _, text = sb.run_standalone(f"thps3-{name}", document, extra={"OT_UNLOCK": "levels", **video_env, **env})
    for path in sorted(out.glob("frame_*.ottx")):
        image = video.read_image(path)
        video.write_png(path.with_suffix(".png"), image.width, image.height, image.rgba())
        path.unlink()
    for path in out.glob("frame_*.otvh"):
        path.unlink()
    return text


def main() -> int:
    imported = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(os.environ.get("OT_TEST_INSTALL", "/mnt/c/VSCode/THPS2/THPSource2-test")) / "Data/Imported"
    base = {"OT_LEVEL_SET": "thps3", "OT_IMPORT_DIR": sw._wine_z_path(imported)}
    first = run("career-a", 2400, {**base, "OT_WATCH_WORDS": f"{SKATER:08x},00561c74"})
    live = [(int(p), int(v, 16)) for p, v in re.findall(r"watch poll (\d+): 0056a960 \w+ -> (\w+)", first) if int(v, 16) != 0]
    if not live:
        print("no skater\n" + "\n".join(l for l in first.splitlines() if "level set" in l or "FATAL" in l or "CRASH" in l))
        return 1
    start, skater = live[-1]
    lst = items(imported / "THPS3/aafoun_t.trg")
    tele, order, at, primed = [], [], max(start + 200, 2600), False   # (after the last menu Enter: the run starts after the goals screen)
    for name, x, y, z in lst:
        # a pickup: the skater a little above it for one poll; a count object: swept through along x, then z, a step every two polls
        path = [(x, y - 40, z)] if not name.startswith("count") else \
            [(x + d, y - 20, z) for d in range(-240, 241, 40)] + [(x, y - 20, z + d) for d in range(-240, 241, 40)]
        if name.startswith("count0") and not primed:
            tele.append(f"{at - 10}:{COUNTS + 4 * 4:08x}=0x4")   # Valves Unjammed (goal row 4) at 4 of 5: the next valve gives it
            primed = True
        for j, (px, py, pz) in enumerate(path):
            for i, v in enumerate((px << 12, py << 12, pz << 12)):
                tele.append(f"{at + 2 * j}:{skater + 8 + 4 * i:08x}={v & 0xFFFFFFFF:#x}")
        order.append((at, name))
        at += 90
    for j, score in enumerate((10000, 30000, 80000)):   # High, Pro, SICK: the run's score (skater +0x16c) past each, checked as it goes up
        tele.append(f"{at + 30 * j}:{skater + 0x16c:08x}={score:#x}")
    order.append((at, "score"))
    at += 120
    frames = [p + 4 for p, _ in order] if os.environ.get("FRAMES") else None
    if frames:
        orig = sb.subprocess.run
        sb.subprocess.run = lambda cmd, **kw: orig(["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24", *cmd], **kw)
    trace = f",{skater + 8:08x},{skater + 0x10:08x}" if os.environ.get("TRACE") else ""
    text = run("career-b", 2 * (at + 200), {**base, "OT_POKE_AT_POLL": ",".join(tele), "OT_RESOLVER_WATCH": WATCH,
                                             "OT_WATCH_WORDS": f"00561c74,{MASK:08x},{COUNTS + 16:08x},{COUNTS + 20:08x},{COUNTS + 28:08x}{trace}"}, frames)
    out = ROOT / "build/play/thps34/career"
    out.mkdir(parents=True, exist_ok=True)
    (out / "run.txt").write_text(text)
    print(f"skater {skater:08x} from poll {start}; items {lst}")
    polls = dict(order)
    for line in text.splitlines():
        m = re.search(r"watch: (\w+)\((.*?)\).*\[poll (\d+)\]", line)
        if m:
            p = int(m.group(3))
            near = max((q for q in polls if q <= p), default=None)
            print(f"   poll {p} after {polls.get(near, '-')}: {m.group(1)}({m.group(2)})")
        elif "watch poll" in line and "00561c74" not in line:
            print("   " + line.strip()[:110])
        elif line.startswith("level set") or "CRASH" in line or "FATAL" in line or "ASSERT" in line:
            print("   " + line[:200])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
