"""THPS3's Foundry in a career run (game mode 1) with its own goal rows (plans THPS3goals.md G1): Arcade CAREER on row 0, Foundry's files over row 0 as
boot.py does them (a mod, row 0's TRG pointer at "aafoun_T"), row 0's ten goal rows poked with Foundry's from the THPS3 exe's level table (types,
thresholds, nouns, cash; the texts poked into rows 1..12's name fields). Arcade CAREER opens on retail's level-goals checklist: it shows THPS3's goals.

    .tools/venv/bin/python scripts/play/thps34/goals.py [DIR] [VAR=value ...]   # DIR: the files (default the test install's Data/Imported/THPS3)

Then the skater is put on each S-K-A-T-E letter and the tape and swept through each count-goal script node (TRG type 1, object 0xcb, opcode 0x42c0 N)
as thps1/goals.py does. That part does not work here (2026-12-21): under Arcade CAREER the object at 0x0056a960 takes the poked position and keeps it
(it never falls) while the skater seen stays at the start, so nothing is picked up. OT_CAREER_TEST=60:0x108 (VAR=value) sets the goal words, but before
PLAY, so the run ends on the Statistics screen, not the strike-out. The PLAY on the checklist takes 1000 to 2900 polls to start the run.

Two runs (same boot, same heap): the skater's address, then the moves. Watches row 0's goal word, the goals got this level and the skater's count
(+0x299c); frames of the checklist, the run and the end screens. build/play/thps34/goals/{run.txt,frame_*.png}.
"""
from __future__ import annotations

import os
import re
import shutil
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
ROW0, STRIDE = 0x0053C1F8, 0x1AC
SKATER = 0x0056A960
KIND = {4: "S", 5: "K", 6: "A", 10: "T", 15: "E", 16: "tape"}
MASK = 0x00568A78   # skater 0's career record +0x0c: row 0's goal word
GOT = 0x0055FD7C    # the goals got this level (Career::give_goal's second write)
WATCH = "00414570,004142e0,0048d7c0,0048d830,0048d8a0"
# Foundry's row in SLUS_014.19's level table (0x800b9404 +0x80): type, count/threshold, noun, cash, text
GOALS = [(0, 10000, None, 100, "High Score - 10,000"), (0, 25000, None, 200, "Pro Score - 25,000"), (0, 75000, None, 500, "SICK Score! - 75,000"),
         (1, 0, None, 150, "Collect S-K-A-T-E"), (4, 5, "VALVES", 150, "Valves Unjammed"), (4, 1, "PRESS", 150, "Activate Press"),
         (5, 1, "Cannonball", 150, "Cannonball over the Halfpipe"), (4, 1, "Grind The Control Booth", 150, "Grind The Control Booth"),
         (6, 0, None, 150, "Find The Secret Tape"), (7, 0, None, 200, "100% Goals, Stats, and Decks")]


def string_pokes(address: int, text: str) -> list[str]:
    data = text.encode() + b"\0"
    data += b"\0" * (-len(data) % 4)
    return [f"0:{address + i:08x}=0x{int.from_bytes(data[i:i + 4], 'little'):x}" for i in range(0, len(data), 4)]


def row_pokes() -> list[str]:
    pokes = [*string_pokes(ROW0, "aafoun_T"), f"0:{ROW0 + 0x4c:08x}=0x{ROW0:x}"]
    place: dict[str, int] = {}
    field, used = 1, 0
    for _, _, noun, _, text in GOALS:
        for s in (text, noun):
            if s and s not in place:   # packed into rows 1..12's 0x40-byte name fields (a noun shares its text's when equal)
                size = (len(s) + 4) & ~3
                if used + size > 0x40:
                    field, used = field + 1, 0
                assert field <= 12, "out of name fields"
                place[s] = ROW0 + STRIDE * field + used
                pokes += string_pokes(place[s], s)
                used += size
    for g, (kind, n, noun, cash, text) in enumerate(GOALS):
        at = ROW0 + 0xB8 + 0x18 * g
        for i, v in enumerate((kind, n, place[noun] if noun else 0, cash, place[text], 0)):
            pokes.append(f"0:{at + 4 * i:08x}=0x{v:x}")
    return pokes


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


def run(name: str, deliveries: int, env: dict, frames: list[int]) -> str:
    out = ROOT / "build/play/thps34/goals"
    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob("frame_*"):
        old.unlink()
    # Arcade's home: CAREER, The Hangar (row 0), then PLAY on its goal checklist; Enter through the end-of-run screens
    keys = [{"poll": p, "key": "enter", "hold": 2} for p in (750, 800, 1000)]   # (the run starts near poll 2900)
    keys += [{"poll": p, "key": "enter", "hold": 2} for p in range(7950, deliveries // 2, 300)]
    video_env = {"OT_VIDEO_DIR": sw._wine_z_path(out), "OT_VIDEO_SDL": sw._wine_z_path(sdl3.dll_path("x64").parent) + "\\",
                 "OT_VIDEO_SHOTS": ",".join(str(f) for f in frames)} if frames else {}
    document = {"name": name, "deliveries": deliveries, "every": 2, "keys": keys, "masks": []}
    _, text = sb.run_standalone(f"thps34-{name}", document, extra={"OT_ARCADE": "1", **video_env, **env})
    for path in sorted(out.glob("frame_*.ottx")):
        image = video.read_image(path)
        video.write_png(path.with_suffix(".png"), image.width, image.height, image.rgba())
        path.unlink()
    for path in out.glob("frame_*.otvh"):
        path.unlink()
    return text


def main() -> int:
    extra = dict(a.split("=", 1) for a in sys.argv[1:] if "=" in a)
    pos = [a for a in sys.argv[1:] if "=" not in a]
    src = Path(pos[0]) if pos else Path(os.environ.get("OT_TEST_INSTALL", "/mnt/c/VSCode/THPS2/THPSource2-test")) / "Data/Imported/THPS3"
    mod = ROOT / "build/play/thps34/disc/mod/aafoun"
    shutil.rmtree(mod, ignore_errors=True)
    (mod / "Data").mkdir(parents=True)
    (mod / "mod.ini").write_text("[Mod]\nName = aafoun\n")
    for f in src.iterdir():
        if f.name.lower().startswith("aafoun_") or f.name.lower() == "aafoun.psx":
            shutil.copy2(f, mod / "Data" / f.name.lower())
    orig = sb.subprocess.run
    sb.subprocess.run = lambda cmd, **kw: orig(["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24", *cmd], **kw)
    base = {"OPENTONY_MODS": sw._wine_z_path(mod)}
    pokes = row_pokes()
    first = run("goals-a", 5400, {**base, "OT_POKE_AT_POLL": ",".join(pokes), "OT_WATCH_WORDS": f"{SKATER:08x},00561c74"}, [])
    live = [(int(p), int(v, 16)) for p, v in re.findall(r"watch poll (\d+): 0056a960 \w+ -> (\w+)", first) if int(v, 16) != 0]
    if not live:
        print("no skater\n" + "\n".join(l for l in first.splitlines() if "FATAL" in l or "CRASH" in l or "challenge:" in l))
        return 1
    start, skater = live[-1]
    lst = items(mod / "Data/aafoun_t.trg")
    tele, order, at = [], [], 3300
    for name, x, y, z in lst:
        path = [(x, y - 40, z)] if not name.startswith("count") else \
            [(x + d, y - 20, z) for d in range(-240, 241, 40)] + [(x, y - 20, z + d) for d in range(-240, 241, 40)]
        for j, (px, py, pz) in enumerate(path):
            for i, v in enumerate((px << 12, py << 12, pz << 12)):
                tele.append(f"{at + 2 * j}:{skater + 8 + 4 * i:08x}={v & 0xFFFFFFFF:#x}")
        order.append((at, name))
        at += 90
    frames = [3200, at + 50, *range(7000, 7901, 150)]
    text = run("goals-b", 16800, {**base, "OT_POKE_AT_POLL": ",".join(pokes + tele), "OT_RESOLVER_WATCH": WATCH, "OT_WATCH_WORDS": f"00561c74,{MASK:08x},{GOT:08x},{skater + 0x299c:08x}", **extra}, frames)
    (ROOT / "build/play/thps34/goals/run.txt").write_text(text)
    print(f"skater {skater:08x} from poll {start}; items {lst}")
    polls = dict(order)
    for line in text.splitlines():
        m = re.search(r"watch: (\w+)\((.*?)\).*\[poll (\d+)\]", line)
        if m:
            p = int(m.group(3))
            near = max((q for q in polls if q <= p), default=None)
            print(f"   poll {p} after {polls.get(near, '-')}: {m.group(1)}({m.group(2)})")
        elif "watch poll" in line:
            p = int(line.split("watch poll ", 1)[1].split(":")[0])
            near = max((q for q in polls if q <= p), default=None)
            print(f"   {line.strip()[:90]}   (after {polls.get(near, '-')})")
        elif line.startswith(("challenge:", "scores:")) or "CRASH" in line or "FATAL" in line or "ASSERT" in line:
            print("   " + line[:200])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
