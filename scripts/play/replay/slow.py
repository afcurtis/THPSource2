"""slow.py INPUT.txt FIRST_POLL LAST_POLL LEVEL TAG [--at N] [--rate-scale F] [VAR=value ...]: a stretch of a player's run replayed headless at the player's own uneven speed.

A slow PC's frames are 2 and 3 ticks long, which a lockstep run at 60 or 30 never plays. The log has a time and a poll on each line: the ticks of each poll between two lines go in
OT_LOCKSTEP_TICKS (standalone_seams.cpp), so the replay is the same every time and takes about 7 s (no picture). FIRST_POLL is the PLAY press or later; it lands on poll --at (400: the
level is up). Prints where the camera was from the skater each 50 polls and the farthest it got (the words of OT_WATCH_WORDS); build/play/replay/slow/TAG/output.txt has every change."""

import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(ROOT), str(ROOT / "scripts")]
import itertools

from input_log_to_script import convert

from tony import standalone_boot as sb
from tony import standalone_warehouse as sw

STAMP = re.compile(r"^\s*(\d+\.\d+)\s+poll\s+(\d+)\s")
VIEW = 0x0055F7CC            # the first viewport record: the camera's place in whole units
PLAYER = 0x0056A960


def ticks_of(lines: list[str], first: int, last: int, at: int, scale: float) -> list[int]:
    """The ticks of each poll of the replay: 1 before the stretch, then what the log's times say, spread evenly between two lines."""
    stamps = [(int(m[2]), float(m[1])) for m in map(STAMP.match, lines) if m and first <= int(m[2]) <= last]
    out, owed = [1] * at, 0.0
    for (p0, t0), (p1, t1) in itertools.pairwise(stamps):
        for _ in range(p1 - p0):
            owed += (t1 - t0) * 60 * scale / (p1 - p0)
            step = min(4, max(1, int(owed)))
            owed = min(4.0, max(0.0, owed - step))
            out.append(step)
    return out


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("log", type=Path)
    parser.add_argument("first", type=int)
    parser.add_argument("last", type=int)
    parser.add_argument("level", type=int)
    parser.add_argument("tag")
    parser.add_argument("--at", type=int, default=400)
    parser.add_argument("--rate-scale", type=float, default=1.0)
    parser.add_argument("--skater", default="054bdd74")
    parser.add_argument("var", nargs="*")
    args = parser.parse_args()
    sb.set_arch(64)
    out = ROOT / "build/play/replay/slow" / args.tag
    out.mkdir(parents=True, exist_ok=True)
    lines = args.log.read_text(errors="replace").splitlines()
    script = out / "input.txt"
    moved = []
    for line in convert(lines)[0]:
        poll, _, rest = line.partition(" ")
        if args.first <= int(poll) <= args.last:
            moved.append(f"{int(poll) - args.first + args.at} {rest}")
    script.write_text("\n".join(moved) + "\n")
    ticks = ticks_of(lines, args.first, args.last, args.at, args.rate_scale)
    skater = int(args.skater, 16)
    words = {skater + 8: "x", skater + 12: "y", skater + 16: "z", VIEW: "cx", VIEW + 4: "cy", VIEW + 8: "cz", skater + 0x30B8: "state"}
    env = {"OT_INPUT_LOG": sw._wine_z_path(script), "OT_LOCKSTEP_TICKS": ",".join(map(str, ticks)), "OT_QUICK_START": f"{args.level},1", "OT_QUICK_MODE": "",
           "OT_UNLOCK": "levels,skaters", "OT_AUTOKICK": "2", "OT_CAMERA_VIEWS": "6", "OT_FREELOOK": "spring", "OT_FREELOOK_SENS": "5", "OT_FREELOOK_STICK": "right",
           "OT_PAD_STICK": "left", "OT_RETAIL_FIXES": "1", "OT_FOG_DISTANCE": "off", "OT_DETAIL_DISTANCE": "max", "OT_FRAME_RATE": "60", "OT_MAX_STATS": "1",
           "OT_WATCH_WORDS": ",".join(f"{a:08x}" for a in (PLAYER, *words))}
    env |= dict(pair.split("=", 1) for pair in args.var)
    polls = args.last - args.first + args.at
    document = {"name": f"slow-{args.tag}", "deliveries": sum(ticks) + 200, "every": 2000, "keys": [], "masks": []}
    finished, text = sb.run_standalone(f"slow-{args.tag}", document, extra=env)
    (out / "output.txt").write_text(text)
    now = dict.fromkeys(words.values(), 0)
    places: dict[int, dict[str, int]] = {}
    for m in re.finditer(r"^watch poll (\d+): (\w+) \w+ -> (\w+)", text, re.MULTILINE):
        value = int(m[3], 16)
        if int(m[2], 16) in words:
            now[words[int(m[2], 16)]] = value - (1 << 32) if value >> 31 else value
            places[int(m[1])] = dict(now)
        elif int(m[2], 16) == PLAYER and value not in (0, skater):
            print(f"the skater is at {value:08x}: --skater {value:08x}")
    worst, said = (0, 0), -1
    for poll, at in sorted(places.items()):
        away = sum((at[a] / 4096 - at[c]) ** 2 for a, c in (("x", "cx"), ("y", "cy"), ("z", "cz"))) ** 0.5
        if poll > 100:
            worst = max(worst, (round(away), poll))
        if poll // 50 != said and poll >= args.at:
            said = poll // 50
            print(f"{poll} skater {at['x'] >> 12} {at['y'] >> 12} {at['z'] >> 12} state {at['state']} camera {at['cx']} {at['cy']} {at['cz']}: {away:.0f} away")
    print(f"{args.tag}: finished={finished} polls {polls} farthest {worst[0]} at poll {worst[1]} {sw.fatal_line(text)[:200]}")


if __name__ == "__main__":
    main()
