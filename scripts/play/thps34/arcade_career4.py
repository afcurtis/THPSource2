"""Arcade CAREER's THPS4 page through the real menus (plans THPS4career.md F6), headless in the 64-bit standalone, with an import that has THPS4's goals.

    .tools/venv/bin/python scripts/play/thps34/arcade_career4.py NAME [--import DIR] [--keep] [--file LINES] STEP [STEP ...] [VAR=value ...]

The game's home is up at about poll 750. STEPS, each at the poll the ones before it end at (the first at 750):
    KEY[:HOLD]     a key (up down left right enter esc or a DirectInput code), HOLD polls (default 3), then 27 polls' wait
    wait:N         N polls
    level          the level just picked loads: up to its skater's first poll + 90 (found by a run of its own; one a call)
    level:POLL:SKATER  the same without that run: what it printed for the same steps up to here (half the time)
    kind:K[:N] icon:ROW to:X,Y,Z    the skater put there, as career4.py's (THPS4 row --row R, default 0)
    pad:B[:HOLD]   as KEY with a pad: a b x y start lb rb up down left right, or an axis pushed over: ls-up ls-down ls-left ls-right
    mouse:X,Y[:B]  the pointer to X,Y of the menus' 512 x 240 layer, then 12 polls' wait; B: left or right pressed there for 4 polls, then 27 polls' wait
    score:N bail   the skater's words, as career4.py's; word:ADDRESS=VALUE any other (a cheat on: word:0056a3a8=0x10000)
    shots:N[:STEP] a frame every STEP (default 10) for N polls from here, on a sheet of its own (a frame's number is about its poll's, less 60 and the loads')
--keep: the progress file of the last run of NAME; --file: its lines first ("0,0,0,0,65535,0 0,1,1,10,0,0": skater, level, bought, paid, goals, items).
Writes build/play/thps34/arcade4/NAME/{run.txt,sheet_*.png,arcade_career4.tsv}; prints the game's thps4: and arcade lines, the asserts and the file.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from career4 import BASES, ICONS, SKATER
from career4 import run as play
from goals4 import Level
from PIL import Image, ImageDraw

from tony import sdl3
from tony import standalone_warehouse as sw
from tony.hal import video

PAD = {"a": 0, "b": 1, "x": 2, "y": 3, "start": 6, "lb": 9, "rb": 10, "up": 11, "down": 12, "left": 13, "right": 14}
STICK = {"ls-left": (0, -32000), "ls-right": (0, 32000), "ls-up": (1, -32000), "ls-down": (1, 32000)}
SCREEN = (640, 480)   # the frames' size, for the pointer
HEADER = "# THPSource2 arcade career THPS4 v1\nskater\tlevel\tbought\tpaid\tgoals\titems\n"


def sheets(out: Path, wide: int = 3, width: int = 420) -> None:
    pictures = []
    for path in sorted(out.glob("frame_*.ottx")):
        image = video.read_image(path)
        picture = Image.frombytes("RGBA", (image.width, image.height), bytes(image.rgba())).convert("RGB")
        picture = picture.resize((width, width * image.height // image.width))
        ImageDraw.Draw(picture).text((4, 4), str(int(re.search(r"\d+", path.stem).group())), fill=(255, 0, 255))
        pictures.append(picture)
        path.unlink()
    for path in out.glob("frame_*.otvh"):
        path.unlink()
    for k in range(0, len(pictures), wide * 4):
        part = pictures[k : k + wide * 4]
        high = part[0].height
        sheet = Image.new("RGB", (wide * width, high * ((len(part) + wide - 1) // wide)))
        for n, picture in enumerate(part):
            sheet.paste(picture, (n % wide * width, n // wide * high))
        sheet.save(out / f"sheet_{k // (wide * 4):02d}.png")


def main() -> int:
    args, steps, extra = sys.argv[1:], [], {}
    imported, name, row, keep, lines = ROOT / "build/thps4-import", "", 0, False, ""
    while args:
        a = args.pop(0)
        if a == "--import":
            imported = Path(args.pop(0)).resolve()
        elif a == "--row":
            row = int(args.pop(0))
        elif a == "--keep":
            keep = True
        elif a == "--file":
            lines = args.pop(0)
        elif "=" in a and not a.startswith("word:"):
            extra[a.split("=", 1)[0]] = a.split("=", 1)[1]
        elif not name:
            name = a
        else:
            steps.append(a)
    if not name:
        print(__doc__)
        return 2
    out = ROOT / "build/play/thps34/arcade4" / name
    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob("*"):
        if not keep or old.suffix != ".tsv":
            old.unlink()
    saved = out / "arcade_career4.tsv"
    if lines:
        saved.write_text(HEADER + "".join(line.replace(",", "\t") + "\n" for line in lines.split()))
    kept = {path: path.read_bytes() for path in out.glob("*.tsv")}
    env = {"OT_QUICK_START": "3,0", "OT_QUICK_MODE": "", "OT_ARCADE": "1", "OT_INITIALS": "TST", "OT_SCORES_FILE": sw._wine_z_path(out / "highscores.tsv"),
           "OT_IMPORT_DIR": sw._wine_z_path(imported), "OT_VIDEO_DIR": sw._wine_z_path(out),
           "OT_VIDEO_SDL": sw._wine_z_path(sdl3.dll_path("x64").parent) + "\\", **extra}
    level = Level(imported / f"THPS4/{BASES[row]}_t.trg") if (imported / f"THPS4/{BASES[row]}_t.trg").exists() else None
    powerups = [(n.index, *level.powerup(n.index)) for n in level.nodes if n.node_type == 5] if level else []
    at, keys, pokes, shots, skater, behind = 750, [], [], set(), 0, 60
    events: list[str] = []

    def script() -> None:   # the pad's and the pointer's events so far (OT_INPUT_LOG, standalone_platform.cpp)
        if events:
            (out / "input.txt").write_text("\n".join(events) + "\n")
            env["OT_INPUT_LOG"] = sw._wine_z_path(out / "input.txt")

    def poke(offset: int, value: int) -> None:
        pokes.append(f"{at}:{skater + offset:08x}={value & 0xFFFFFFFF:#x}")

    def put(position: tuple[int, int, int]) -> None:
        for i, v in enumerate((position[0], position[1] - 40, position[2])):
            poke(8 + 4 * i, v << 12)
            poke(0x4C + 4 * i, 0)

    for step in steps:
        what, _, rest = step.partition(":")
        parts = rest.split(":") if rest else []
        if what == "wait":
            at += int(parts[0])
        elif what == "pad":
            hold = int(parts[1]) if len(parts) > 1 else 3
            if parts[0] in STICK:
                axis, value = STICK[parts[0]]
                events += [f"{at} pad axis {axis} {value}", f"{at + hold} pad axis {axis} 0"]
            else:
                events += [f"{at} pad down {PAD[parts[0]]}", f"{at + hold} pad up {PAD[parts[0]]}"]
            at += hold + 27
        elif what == "mouse":
            x, y = (int(v) * size // full for v, size, full in zip(parts[0].split(","), SCREEN, (512, 240)))
            events.append(f"{at} mouse {x} {y} 0")
            at += 12
            if len(parts) > 1:
                events += [f"{at} mouse {x} {y} {1 if parts[1] == 'left' else 2}", f"{at + 4} mouse {x} {y} 0"]
                at += 31
        elif what == "level" and parts:
            first, skater = int(parts[0]), int(parts[1], 16)
            behind += first - at + 15
            at = first + 90
        elif what == "level":
            script()
            text = play("thps4-arcade-a", 2 * (at + 900), keys, {**env, "OT_VIDEO_SHOTS": "1", "OT_WATCH_WORDS": f"{SKATER:08x}"})
            live = [(int(p), int(v, 16)) for p, v in re.findall(r"watch poll (\d+): 0056a960 \w+ -> (\w+)", text) if int(v, 16) != 0 and int(p) > at - 40]
            for path, data in kept.items():
                path.write_bytes(data)
            if not live:
                (out / "run.txt").write_text(text)
                print("no level was loaded")
                return 1
            print(f"skater {live[-1][1]:08x} from poll {live[-1][0]}")
            behind += live[-1][0] - at + 15
            at, skater = live[-1][0] + 90, live[-1][1]
        elif what == "shots":
            shots |= {at + k - behind for k in range(0, int(parts[0]), int(parts[1]) if len(parts) > 1 else 10)}
        elif what == "kind":
            put([p for _, k, p, _ in powerups if k == int(parts[0], 16)][int(parts[1]) if len(parts) > 1 else 0])
        elif what == "icon":
            put(next(p for _, k, p, last in powerups if k in ICONS and last == int(parts[0])))
        elif what == "to":
            put(tuple(int(v) for v in parts[0].split(",")))
        elif what == "score":
            poke(0x16C, int(parts[0]))
        elif what == "bail":
            poke(0x174, 1)
        elif what == "word":
            pokes.append(f"{at}:{parts[0]}")
        else:
            hold = int(parts[0]) if parts else 3
            keys.append({"poll": at, "key": int(what, 0) if what[0].isdigit() else what, "hold": hold})
            at += hold + 27
    script()
    if pokes:
        env["OT_POKE_AT_POLL"] = ",".join(pokes)
    text = play("thps4-arcade-b", 2 * (at + 40), keys, {**env, "OT_VIDEO_SHOTS": ",".join(map(str, sorted(shots))) or "1"})
    (out / "run.txt").write_text(text)
    sheets(out)
    for line in text.splitlines():
        if line.startswith("thps4:") or re.search(r"FATAL|CRASH|ASSERT|TO BEAT for mode 4, level 3|arcade: mode|cheat|not kept|could not", line):
            print("   " + line[:220])
    print(saved.read_text() if saved.exists() else "no arcade_career4.tsv")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
