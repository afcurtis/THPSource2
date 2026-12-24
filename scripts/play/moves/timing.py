"""Trick input by timing (plans LaunchFixes.md M4a): many tries in one headless run at a frame rate, key times in milliseconds, what the game made of each.

    .tools/venv/bin/python scripts/play/moves/timing.py TAG RATE LEVEL TRIES.json [--at X,Y,Z] [--ride DX,DZ[:V]] [--every MS] [--phase MS] [--kits DIR] [VAR=value ...]

TRIES.json: a list of {"name": ..., "keys": [[key, down ms, up ms], ...], "at": "X,Y,Z", "ride": "DX,DZ:V", "poke": {"2f70": 3072000, "50@300": -90000}}: each try starts with the skater put at
its place (or --at; or where the level starts him), riding; its keys are pressed at those times. A poke is a word of the
skater, at the start or @ms. A key is up, down, left, right, jump, grab, flip, grind or a DirectInput
code. The keyboard is looked at once a frame, as the game does it, so a press that no frame sees is lost. --phase moves every key time. --kits: another
build's folder with opentony_spike.exe and opentony_standalone.dll (a release's Build/).
Writes build/play/moves/timing/TAG/result.json: a try's words by poll as they change, relative to its start in ms. `tries()` is for other scripts.
"""
from __future__ import annotations

import json
import math
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from moves import PLAYER, ROOT, placed, run, sb, signed

KEYS = {"up": 0xC8, "down": 0xD0, "left": 0xCB, "right": 0xCD, "jump": 0x50, "grab": 0x4D, "flip": 0x4B, "grind": 0x48}
WORDS = {0x8: "x", 0xC: "y", 0x10: "z", 0x50: "vy", 0x30B8: "state", 0x2858: "stack", 0x29C4: "name", 0x2C68: "running", 0x2F64: "bail", 0x16C: "score", 0x2BD8: "queue", 0x2F50: "wall"}


def spans(keys: list, rate: float, start: int, phase: float) -> list[dict]:
    out = []
    for key, down, up in keys:
        code = KEYS.get(key) or int(key, 0)
        first, last = math.ceil((down + phase) * rate / 1000 - 1e-9), math.ceil((up + phase) * rate / 1000 - 1e-9)
        if last > first:
            out.append({"poll": start + first, "key": code, "hold": last - first})
    return out


def tries(tag: str, rate: int, level: int, todo: list[dict], every: float = 1600, phase: float = 0, at: str = "", ride: str = "", extra: dict | None = None) -> list[dict]:
    env = {"OT_QUICK_START": f"{level},0", "OT_QUICK_MODE": "", "OT_FRAME_RATE": "" if rate == 30 else str(rate), **(extra or {})}
    first = run(f"timing-{tag}-a", 900 * max(1, rate // 60), [], {**env, "OT_WATCH_WORDS": f"{PLAYER:08x}"})
    live = [(int(p), int(v, 16)) for p, v in re.findall(r"watch poll (\d+): 0056a960 \w+ -> (\w+)", first) if int(v, 16) != 0]
    out = ROOT / "build/play/moves/timing" / tag
    out.mkdir(parents=True, exist_ok=True)
    if not live:
        (out / "run.txt").write_text(first)
        raise SystemExit(f"{tag}: no skater ({out}/run.txt)")
    start, skater = live[-1]
    begin, step = start + rate, math.ceil(every * rate / 1000)
    keys, pokes = [], []
    for k, one in enumerate(todo):
        poll = begin + k * step
        for what in (f"to:{one.get('at', at)}", f"ride:{one.get('ride', ride)}"):
            if not what.endswith(":"):
                pokes += placed(what, poll, skater)
        for where, value in one.get("poke", {}).items():
            offset, _, ms = where.partition("@")
            pokes.append(f"{poll + (2 + round(int(ms) * rate / 1000) if ms else 0)}:{skater + int(offset, 16):08x}={value & 0xFFFFFFFF:#x}")
        keys += spans(one["keys"], rate, poll + 2, phase)
    text = run(f"timing-{tag}-b", round((begin + len(todo) * step) * 1.15) + rate, keys,
               {**env, "OT_WATCH_WORDS": ",".join(f"{skater + k:08x}" for k in WORDS), "OT_POKE_AT_POLL": ",".join(pokes)})
    (out / "run.txt").write_text(text)
    found: list[dict] = [{**one, "seen": []} for one in todo]
    now: dict[str, int] = dict.fromkeys(WORDS.values(), 0)
    for m in re.finditer(r"watch poll (\d+): (\w+) \w+ -> (\w+)", text):
        word = WORDS.get(int(m[2], 16) - skater)
        if word:
            now[word] = signed(int(m[3], 16))
            k, rest = divmod(int(m[1]) - begin, step)
            if 0 <= k < len(found):
                ms = round((rest - 2) * 1000 / rate)
                if found[k]["seen"] and found[k]["seen"][-1][0] == ms:
                    found[k]["seen"].pop()
                found[k]["seen"].append([ms, dict(now)])
    (out / "result.json").write_text(json.dumps(found))
    return found


def main() -> int:
    args, extra, plain, options = sys.argv[1:], {}, [], {"--at": "", "--ride": "", "--every": "1600", "--phase": "0", "--kits": ""}
    while args:
        a = args.pop(0)
        if a in options:
            options[a] = args.pop(0)
        elif re.match(r"[A-Z_0-9]+=", a):
            extra[a.split("=", 1)[0]] = a.split("=", 1)[1]
        else:
            plain.append(a)
    if len(plain) != 4:
        print(__doc__)
        return 2
    tag, rate, level, path = plain
    if options["--kits"]:
        sb.kits_dir = lambda: Path(options["--kits"]).resolve()
    for one in tries(tag, int(rate), int(level), json.loads(Path(path).read_text()), float(options["--every"]), float(options["--phase"]), options["--at"], options["--ride"], extra):
        last = None
        print("==", one["name"])
        for ms, words in one["seen"]:
            shown = {k: words[k] for k in ("state", "stack", "name", "running", "bail", "queue")}
            if shown != last:
                last = shown
                print(f"  {ms:5} at {words['x'] >> 12},{words['y'] >> 12},{words['z'] >> 12} {shown} score {words['score']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
