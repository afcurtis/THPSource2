"""The moves of other games (plans PSXAssets.md A7), played headless: a free skate on a level, steps by poll, the skater's place, state, pad and trick stack traced.

    .tools/venv/bin/python scripts/play/moves/moves.py LEVEL [--name NAME] STEP [STEP ...] [VAR=value ...]     e.g. OT_MOVES=thps4

STEPS, in order, from the poll the skater is there (+ 30):
    wait:N              N polls
    to:X,Y,Z            the skater there (world units), at rest
    ride:DX,DZ[:V[:UP]] turned that way (its orientation too) and moving at V (default 60000), UP of it upwards
    key:CODE[+CODE][:HOLD]   DirectInput codes or names, HOLD polls (default 4)
    hold:CODE[+CODE]:N  the same without waiting for it
    from:POLL           the steps after it start at that poll (of the same boot, read from an earlier run)
    poke:ADDR=VALUE     a word of the game's memory (hex both; `+OFF` for the skater's own)
    when:STATE          (a third run) the steps after it start at the poll the state (+0x30b8) first is STATE after this step

Prints a line a poll the traced words change at. Writes build/play/moves/NAME/run.txt. The boot is the same every run (the same heap), so the runs line up.
Default keys: numpad 1 (0x4f) Nollie and 3 (0x51) Switch (L2 and R2), 7 and 9 the spins, 4 (0x4b) flip, 6 (0x4d) grab, 2 (0x50) jump, 8 (0x48) grind; the arrows
"""
from __future__ import annotations

import math
import re
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))

from tony import standalone_boot as sb

sb.set_arch("64")
PLAYER = 0x0056A960
CLOCK = 0x005685F4
WORDS = {0x8: "x", 0xC: "y", 0x10: "z", 0x4C: "vx", 0x50: "vy", 0x54: "vz", 0x30B8: "state", 0x30C4: "vert", 0x2DD4: "manual", 0x2858: "stack", 0x3064: "trick",
         0xF4: "anim", 0x3110: "upy", 0x2F64: "bail", 0x16C: "score", 0x168: "combo"}
SHOWN = ("state", "vert", "manual", "stack", "trick", "anim", "bail", "score")


def run(name: str, polls: int, keys: list[dict], env: dict) -> str:
    return sb.run_standalone(name, {"name": name, "deliveries": 2 * polls, "every": 2, "keys": keys, "masks": []}, extra=env)[1]


def signed(value: int) -> int:
    return value - (1 << 32) if value >> 31 else value


def placed(step: str, at: int, skater: int) -> list[str]:
    """The pokes of a `to:` or `ride:` step at a poll"""
    what, _, rest = step.partition(":")
    parts, words = rest.split(":"), {}
    if what == "to":
        for i, v in enumerate(int(v) for v in parts[0].split(",")):
            words[8 + 4 * i], words[0x4C + 4 * i] = v << 12, 0
    else:
        dx, dz = (float(v) for v in parts[0].split(","))
        length = math.hypot(dx, dz)
        dx, dz = dx / length, dz / length
        speed = int(parts[1]) if len(parts) > 1 else 60000
        packed = struct.unpack("<5I", struct.pack("<10h", *(round(4096 * c) for c in (-dz, 0, -dx, 0, -1, 0, dx, 0, -dz, 0))))
        words |= {0x2E58 + 4 * i: value for i, value in enumerate(packed)}
        words |= {0x4C + 4 * i: round(v) for i, v in enumerate((dx * speed, -int(parts[2]) if len(parts) > 2 else 0, dz * speed))}
    return [f"{at}:{skater + offset:08x}={value & 0xFFFFFFFF:#x}" for offset, value in words.items()]


def write_png(path: Path, width: int, height: int, rgb: bytes) -> None:
    def chunk(kind: bytes, body: bytes) -> bytes:
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    rows = b"".join(b"\0" + rgb[y * width * 3:(y + 1) * width * 3] for y in range(height))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows, 6)) + chunk(b"IEND", b""))


def polls_of(text: str, skater: int) -> dict[int, dict[str, int]]:
    now, out = dict.fromkeys(WORDS.values(), 0), {}
    for m in re.finditer(r"watch poll (\d+): (\w+) \w+ -> (\w+)", text):
        word = WORDS.get(int(m[2], 16) - skater)
        if word:
            now[word] = signed(int(m[3], 16))
            out[int(m[1])] = dict(now)
    return out


def show(polls: dict[int, dict[str, int]], first: int, every: int) -> None:
    last, shown = None, -10**9
    for poll in sorted(polls):
        now = dict(polls[poll])
        now["anim"] = now["anim"] >> 16 & 0xFFFF
        key = tuple(now[k] for k in SHOWN)
        if poll < first or (key == last and poll - shown < every):
            continue
        last, shown = key, poll
        print(f"{poll}: at {now['x'] >> 12},{now['y'] >> 12},{now['z'] >> 12} v {now['vx']},{now['vy']},{now['vz']} up {now['upy']} | " +
              " ".join(f"{k} {now[k]:x}" if k == "anim" else f"{k} {now[k]}" for k in SHOWN))


def main() -> int:
    args, steps, extra, name, level, every = sys.argv[1:], [], {}, "", None, 10**9
    while args:
        a = args.pop(0)
        if a == "--name":
            name = args.pop(0)
        elif a == "--every":
            every = int(args.pop(0))
        elif "=" in a and not a.startswith("poke:"):
            extra[a.split("=", 1)[0]] = a.split("=", 1)[1]
        elif level is None:
            level = int(a)
        else:
            steps.append(a)
    if level is None:
        print(__doc__)
        return 2
    out = ROOT / "build/play/moves" / (name or f"level{level}")
    out.mkdir(parents=True, exist_ok=True)
    env = {"OT_QUICK_START": f"{level},0", "OT_QUICK_MODE": "", **extra}
    first = run("moves-a", 900, [], {**env, "OT_WATCH_WORDS": f"{PLAYER:08x}"})
    live = [(int(p), int(v, 16)) for p, v in re.findall(r"watch poll (\d+): 0056a960 \w+ -> (\w+)", first) if int(v, 16) != 0]
    if not live:
        (out / "run.txt").write_text(first)
        print("no skater\n" + "\n".join(line for line in first.splitlines() if re.search(r"FATAL|CRASH|ASSERT|options:|moves:", line)))
        return 1
    start, skater = live[-1]
    watch = ",".join(f"{skater + k:08x}" for k in WORDS)

    def play(done: list[str], at: int, tail: int) -> tuple[str, int, int]:
        pokes, keys, traced = [], [], at

        for step in done:
            what, _, rest = step.partition(":")
            parts = rest.split(":") if rest else []
            if what == "wait":
                at += int(parts[0])
                continue
            if what == "from":
                at = int(parts[0])
                continue
            if what in ("key", "hold"):
                hold = int(parts[1]) if len(parts) > 1 else 4
                keys.extend({"poll": at, "key": int(k, 0) if k[0].isdigit() else k, "hold": hold} for k in parts[0].split("+"))
                at += hold + 2 if what == "key" else 0
                continue
            if what in ("to", "ride"):
                pokes += placed(step, at, skater)
            elif what == "poke":
                where, value = parts[0].split("=")
                pokes.append(f"{at}:{(skater + int(where[1:], 16) if where[0] == '+' else int(where, 16)):08x}={value}")
            else:
                raise SystemExit(f"unknown step {step}")
            at += 2
        text = run("moves-b", at + tail, keys, {**env, "OT_WATCH_WORDS": watch, "OT_POKE_AT_POLL": ",".join(pokes)})
        return text, at, traced

    done: list[str] = []
    text, traced = "", start + 30
    for k, step in enumerate(steps):
        if not step.startswith("when:"):
            done.append(step)
            continue
        _, state, *skip = step.split(":")
        text, at, _ = play(done, start + 30, 1200)
        seen = polls_of(text, skater)
        found = [p for p in sorted(seen) if p > at and seen[p]["state"] == int(state) and seen.get(p - 1, seen[p])["state"] != -1]
        entered = [p for p in found if [seen[q]["state"] for q in sorted(seen) if q < p][-1] != int(state)]
        if not entered:
            print(f"state {state} never came after poll {at}")
            break
        done.append(f"from:{entered[0] + (int(skip[0]) if skip else 0)}")
    text, at, _ = play(done, start + 30, 240)
    (out / "run.txt").write_text(text)
    print(f"skater {skater:08x} from poll {start}; steps end at poll {at}: {' '.join(done)}")
    show(polls_of(text, skater), traced, every)
    for line in text.splitlines():
        if re.search(r"FATAL|CRASH|ASSERT|moves:", line):
            print("   " + line[:200])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
