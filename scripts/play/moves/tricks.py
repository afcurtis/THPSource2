"""Tricks of the merged list (docs/launcher/trick-sets.md "Imported tricks"), each done once headless with frames of it: does it play, pay and look right.

    .tools/venv/bin/python scripts/play/moves/tricks.py TAG LEVEL [--import DIR] [--at X,Y,Z] [--ride DX,DZ[:V]] [--hang N] [--jump 0] [--out N] [--then AFTER:CODE[:HOLD],...] [--every N] [--gap N] TRICK [TRICK ...] [VAR=value ...]

Needs `cmake --build build/native --target opentony_trick_list_test` (its --list is the list as launcher and game make it). Up to five specials and 24 ordinary air
tricks a run; each on buttons of its own, done one after another GAP polls apart: the skater put at --at, riding --ride, the special meter full, the trick's keys. An ollie
first but for a manual (--jump 0: none, for a place above a rail or a ride up to a lip); --hang N holds him in the air N polls, long enough for
the trick; --out N: an ollie off a rail or lip, or out of a manual, N polls after the button;
--then: keys after the last trick (the pause menu, Watch Replay), AFTER polls from its GAP's end.
Prints the score, the trick's animation and state by poll; frames every N in build/play/moves/TAG/, and `sheet.png` of the skater:
a row a trick, a column for each of --sheet, polls after the button (frames run about 50 ahead of the polls).
"""
from __future__ import annotations

import re
import subprocess
import sys

sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parents[1] / "thps1"))
import moves
from moves import PLAYER, ROOT, WORDS, polls_of, run, show
from sheet import read_png

from tony import sdl3
from tony import standalone_boot as sb
from tony import standalone_warehouse as sw
from tony.hal import video

ARROWS = {1: (0xC8,), 2: (0xD0,), 3: (0xCB,), 4: (0xCD,), 5: (0xC8, 0xCB), 6: (0xC8, 0xCD), 7: (0xD0, 0xCB), 8: (0xD0, 0xCD)}
BUTTON = {9: 0x4D, 10: 0x4B, 12: 0x48}   # Grab, Flip, Grind
JUMP = 0x50
FULL = 0x2EE000


def tables() -> tuple[list[list[int]], list[list[int]]]:
    text = (ROOT / "src/runtime/trick_combo_tables.cpp").read_text()
    rows = [[int(w, 16) for w in re.findall(r"0x(\w+)U", line)] for line in re.findall(r"ComboWords\{([^}]*)\}", text)]
    rows = [r[1:1 + r[0]] for r in rows]
    return rows[:30], rows[-36:]


def catalog(imported: str) -> tuple[str, dict[str, tuple[int, int]]]:
    data = ROOT / "build/assets/all-pkr/files/data"
    text = subprocess.run([ROOT / "build/native/opentony_trick_list_test", "--list", data / "TRICKS.BIN", data / "SK2ANIM.PSX", imported], capture_output=True, text=True, check=True).stdout
    head, *rows = [line.split("\t") for line in text.splitlines()]
    return head[1], {r[3]: (int(r[0]), int(r[2], 16)) for r in rows}


def main() -> int:
    args, extra, names = sys.argv[1:], {}, []
    options = {"--import": str(ROOT / "build/psx-assets/imported"), "--at": "", "--ride": "", "--hang": "0", "--jump": "1", "--out": "0", "--then": "", "--sheet": "-56,-46,-36,-28,-20,-12,-4,100", "--box": "220,180,420,440", "--every": "6", "--gap": "260", "--lead": "30"}
    while args:
        a = args.pop(0)
        if a in options:
            options[a] = args.pop(0)
        elif re.match(r"[A-Z_0-9]+=", a):
            extra[a.split("=", 1)[0]] = a.split("=", 1)[1]
        else:
            names.append(a)
    tag, level, *names = names
    ident, tricks = catalog(options["--import"])
    ordinary, special = tables()
    block, keys_of = [0xFF] * 0x35, {}
    used: set[int] = set()
    for name in names:
        index, flags = tricks[name.lower()]
        if flags & 0x8000:
            slot = sum(1 for k in range(5) if block[0x2B + k] != 0xFF)
            grind = bool(flags & 0x4800)
            combo = next(k for k, c in enumerate(special) if k not in used and (c[-1] == 12) == grind and {c[0], c[1]} != {1, 2})
            used.add(combo)
            block[0x2B + slot], block[0x30 + slot], keys_of[name] = index, combo, special[combo]
        else:
            slot = next(k for k in range(6, 22) if block[k] == 0xFF)
            block[slot], keys_of[name] = index, ordinary[slot]
    out = ROOT / "build/play/moves" / tag
    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob("*.png"):
        old.unlink()
    env = {"OT_QUICK_START": f"{level},0", "OT_QUICK_MODE": "", "OT_QUICK_TRICKS": bytes(block).hex(), "OT_TRICK_LIST": ident, "OT_IMPORT_DIR": sw._wine_z_path(sb.Path(options["--import"]).resolve()),
           **extra}
    real = subprocess.run
    first = run(f"{tag}-a", 900, [], {**env, "OT_WATCH_WORDS": f"{PLAYER:08x}"})
    print("\n".join(line for line in first.splitlines() if re.search(r"FATAL|CRASH|ASSERT|tricks:", line)))
    live = [(int(p), int(v, 16)) for p, v in re.findall(r"watch poll (\d+): 0056a960 \w+ -> (\w+)", first) if int(v, 16) != 0]
    if not live:
        return 1
    start, skater = live[-1]
    at, keys, pokes, spans = start + 40, [], [], []

    def poke(poll: int, offset: int, value: int) -> None:
        pokes.append(f"{poll}:{skater + offset:08x}={value & 0xFFFFFFFF:#x}")

    def key(poll: int, code: int, hold: int) -> None:
        keys.append({"poll": poll, "key": code, "hold": hold})

    hang = int(options["--hang"])
    for name in names:
        flags = tricks[name.lower()][1]
        begin = at
        steps = ([f"to:{options['--at']}"] if options["--at"] else []) + ([f"ride:{options['--ride']}"] if options["--ride"] else [])
        for step in steps:
            pokes += moves.placed(step, at, skater)
            at += 2
        poke(at, 0x2F70, FULL)
        at += int(options["--lead"])
        if not flags & 0x2000 and options["--jump"] != "0":
            key(at, JUMP, 6)
            at += 16
        for poll in range(at, at + (0 if flags & 0x2000 else hang)):
            poke(poll, 0x50, 0)
        poke(at, 0x2F70, FULL)
        at += 4
        *directions, button = keys_of[name]
        for k, d in enumerate(directions):
            last = k + 1 == len(directions)
            for code in ARROWS[d]:
                key(at, code, 12 if last else 4)
            at += 4 if last else 8
        key(at, BUTTON[button], 40 if button == 12 else 24)
        if options["--out"] != "0":
            key(at + int(options["--out"]), JUMP, 6)
        spans.append((name, begin, at))
        at = begin + int(options["--gap"])
    for press in options["--then"].split(",") if options["--then"] else []:
        after, code, *hold = press.split(":")
        key(at + int(after), int(code, 0), int(hold[0]) if hold else 4)
    at = max([at, *(k["poll"] + 200 for k in keys)])
    env |= {"OT_VIDEO_DIR": sw._wine_z_path(out), "OT_VIDEO_SDL": sw._wine_z_path(sdl3.dll_path().parent.parent / "x64") + "\\",
            "OT_VIDEO_SHOTS": ",".join(str(f) for f in range(start, at + 60, int(options["--every"])))}
    sb.subprocess.run = lambda cmd, **kw: real(["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24", *cmd], **kw)
    watch = ",".join(f"{skater + k:08x}" for k in WORDS)
    text = run(f"{tag}-b", at + 60, keys, {**env, "OT_WATCH_WORDS": watch, "OT_POKE_AT_POLL": ",".join(pokes)})
    (out / "run.txt").write_text(text)
    print("\n".join(line[:200] for line in text.splitlines() if re.search(r"FATAL|CRASH|ASSERT", line)))
    print(f"skater {skater:08x} from poll {start}")
    seen = polls_of(text, skater)
    for name, begin, pressed in spans:
        print(f"== {name}: poll {begin}, button at {pressed}")
        show({p: w for p, w in seen.items() if begin <= p < begin + int(options["--gap"])}, begin, 10**9)
    for path in sorted(out.glob("frame_*.ottx")):
        image = video.read_image(path)
        pixels = bytes(image.pixels)
        rgb = bytearray(image.width * image.height * 3)
        rgb[0::3], rgb[1::3], rgb[2::3] = pixels[2::4], pixels[1::4], pixels[0::4]
        moves.write_png(path.with_suffix(".png"), image.width, image.height, bytes(rgb))
        path.unlink()
    for path in out.glob("frame_*.otvh"):
        path.unlink()
    frames = sorted(int(path.stem[6:]) for path in out.glob("frame_*.png"))
    x0, y0, x1, y1 = (int(v) for v in options["--box"].split(","))
    rows: list[bytes] = []
    columns = [int(v) for v in options["--sheet"].split(",")]
    for _, _, pressed in spans if frames else []:
        cells = []
        for after in columns:
            near = min(frames, key=lambda f: abs(f - pressed - after))
            width, height, pixels = read_png(str(out / f"frame_{near:05d}.png"))
            size = len(pixels) // (width * height)
            cells.append([bytes(pixels[(y * width + x0) * size:(y * width + x1) * size]) for y in range(y0, y1)])
        rows += [b"".join(cell[y] for cell in cells) for y in range(y1 - y0)]
    if rows:
        moves.write_png(out / "sheet.png", (x1 - x0) * len(columns), len(rows), b"".join(rows))
    print(len(frames), "frames in", out)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
