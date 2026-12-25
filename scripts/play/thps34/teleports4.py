"""THPS4's teleports (trigger command 0x12c), each ridden into headless (plans PolishList3.md M4): it lands at its place, facing the right way, its speed kept.

    .tools/venv/bin/python scripts/play/thps34/teleports4.py K [MODE] [NODE ...] [VAR=value ...]

K: 0 College, 1 San Francisco, 2 Alcatraz, 6 London. MODE: free (default), single, career. Runs career4.py (its frames and run.txt under level K's MODE) and reads its trace.
OT_RIDE=kart rides the golf cart in (free only). Several at once: WINEPREFIX=... (.tools/wineprefix-head-w00 ..) of its own for each.
"""
from __future__ import annotations

import math
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from career4 import BASES
from goals4 import Level

# the teleport's node: the skater's place before its trigger, the way it rides, its speed, the speed upwards
RIDES = {
    0: {179: ("2239,-700,-8300", "0,1", 100000, 0), 1118: ("8800,-100,-5826", "1,0", 100000, 0)},
    1: {25: ("4349,-40,5250", "0,1", 100000, 0), 28: ("-7800,-60,-3000", "-1,0", 100000, 0)},
    2: {122: ("1253,-1350,7726", "1,0", 2000, -60000), 210: ("948,60,4300", "0,1", 100000, 0), 211: ("1458,-1320,5750", "0,-1", 100000, 0),
        212: ("-150,60,27258", "-1,0", 100000, 0), 213: ("8500,2550,1704", "-1,0", 100000, 0), 214: ("3300,20,3114", "1,0", 100000, 0),
        1163: ("3950,960,3130", "-1,0", 100000, 0)},
    6: {537: ("-2830,-100,14850", "-0.46,0.89", 100000, 0), 1114: ("-2500,350,9600", "1,0", 100000, 0), 1116: ("1556,-120,2750", "0,1", 100000, 0)},
}
LINE = re.compile(r"(\d+): (-?\d+),(-?\d+),(-?\d+) state (\d+) speed (-?\d+),(-?\d+),(-?\d+)")


def main() -> int:
    args = sys.argv[1:]
    extra = [a for a in args if "=" in a]
    args = [a for a in args if "=" not in a]
    row = int(args.pop(0))
    mode = args.pop(0) if args and not args[0].isdigit() else "free"
    nodes = [int(a) for a in args] or list(RIDES[row])
    level = Level(ROOT / "build/thps4-import" / "THPS4" / f"{BASES[row]}_t.trg")

    def place(node: int) -> tuple[int, ...]:
        n = level.nodes[node]
        at = (n.offset + 2 * level.u16(n.offset + 2) + 7) & ~3
        return tuple(int.from_bytes(level.data[at + 4 * k : at + 4 * k + 4], "little", signed=True) for k in range(3))

    steps = ["trace"]
    for node in nodes:
        at, way, speed, up = RIDES[row][node]
        steps += [f"to:{at}", f"ride:{way}:{speed}:{up}", "wait:34"]
    env = ["OT_THPS4_GOT=8"] if mode == "career" else [f"OT_QUICK_MODE={mode}", "OT_THPS4_CAREER=0"]
    out = subprocess.run([sys.executable, str(ROOT / "scripts/play/thps34/career4.py"), str(row), "--name", f"teleports-{row}-{mode}{'-kart' if 'OT_RIDE=kart' in extra else ''}", *steps, *env, *extra],
                         capture_output=True, text=True, check=False).stdout
    lines = out.splitlines()
    missing, last = 0, -1
    for node in nodes:
        to, look = (place(k) for k in level.links(node))
        said = f"teleported to {to[0]},{to[1]},{to[2]}"
        k = next((i for i, line in enumerate(lines) if i > last and said in line), -1)
        last = max(k, last)
        before = LINE.search(lines[k - 1]) if k > 0 else None
        after = [m for m in (LINE.search(line) for line in lines[k + 1 : k + 8]) if m and int(m[1]) > int(before[1])] if before else []
        if not before or not after:
            missing += 1
            print(f"node {node}: NOT TAKEN")
            continue
        x, y, z, state, vx, _, vz = (int(v) for v in after[0].groups()[1:])
        want, got = math.atan2(look[0] - to[0], look[2] - to[2]), math.atan2(vx, vz)
        off = abs(math.degrees(math.remainder(got - want, 2 * math.pi)))
        far = math.dist((x, z), (to[0], to[2]))
        was = math.hypot(int(before[6]), int(before[8]))
        good = far < 200 and abs(y - to[1]) < 400 and (off < 12 or was < 5000)
        missing += not good
        print(f"node {node}: {'ok' if good else 'WRONG'} to {to} now {(x, y, z)} state {state} heading off {off:.0f} degrees, speed {was:.0f} -> {math.hypot(vx, vz):.0f}")
    print("\n".join(line for line in lines if re.search("FATAL|CRASH|no skater", line)))
    return 1 if missing else 0


if __name__ == "__main__":
    raise SystemExit(main())
