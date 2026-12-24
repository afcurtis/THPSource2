"""How evenly traffic and other scripted movers are drawn, headless: python scripts/play/qs/movers.py LEVEL RATE [RATE ...] [--frames N] [--set thps1|thps3|thps4] [--all] [--from TRACE] [POLL:KEY:HOLD ...] [VAR=value ...]

A Free Skate quick start at each frame rate (lockstep) with OT_MOVER_TRACE: the place and turn every moving object is drawn at, frame by frame. For each car (--all: each object that moves) prints
the speed over the run, the steps a frame (least, median, most), the frames that repeat or double (its speed under half or over 1.5 times the frames around it), and the same of its turn. --from: a run.txt already there (a run on the Windows rig, realtime). Runs: build/play/qs/movers-LEVEL-RATE/."""
import itertools
import re
import statistics
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
CAR = "005184e0"


def report(text: str, rate: int, every: bool) -> None:
    tracks: dict[tuple[str, str, str], dict[int, list[float]]] = {}
    scales: list[int] = []
    for line in text.splitlines():
        if line.startswith("mover frame:"):
            scales.append(int(line.split()[3]))
        elif (m := re.match(r"mover: (\w+) (\w+) (\w+) (\S+) (\S+) (\S+) (\d+) (\d+) (\d+)", line)) and (every or m.group(2) == CAR):
            tracks.setdefault(m.groups()[:3], {})[len(scales) - 1] = [float(v) for v in m.groups()[3:]]
    print(f"{rate} fps: {len(scales)} frames, {len(tracks)} objects, frame scales {min(scales, default=0)}..{max(scales, default=0)}")
    for (address, vtable, kind), at in sorted(tracks.items()):
        # (the first second is the level's start; the words are drawn a frame after the time they moved by: frame f + 1 moves by the scale of frame f)
        frames = [f for f in sorted(at) if f >= rate and f + 1 in at and f + 1 < len(scales)]
        steps = [sum((b - a) ** 2 for a, b in zip(at[f][:3], at[f + 1][:3], strict=True)) ** 0.5 for f in frames]
        turns = [abs((at[f + 1][4] - at[f][4] + 2048) % 4096 - 2048) for f in frames]
        if not steps or (max(steps) == 0 and max(turns) == 0):
            continue
        time = [scales[f] / 256 / 30 for f in frames]
        speeds = [d / t for d, t in zip(steps, time, strict=True)]
        spins = [d / t for d, t in zip(turns, time, strict=True)]

        def odd(values: list[float], least: float) -> tuple[int, int]:   # frames slower than half, or faster than 1.5 times, the five each side of them
            slow = fast = 0
            for k in range(5, len(values) - 5):
                near = statistics.median(values[k - 5:k] + values[k + 1:k + 6])
                if near > least:
                    slow += values[k] < 0.5 * near
                    fast += values[k] > 1.5 * near
            return slow, fast

        jumps = sum(d > 512 for d in steps)
        change = [abs(b - a) for a, b in itertools.pairwise(speeds)]
        print(f"  {address} {vtable} type {kind}: {sum(d for d in steps if d <= 512) / sum(time):.0f} units a second, step {min(steps):.2f} / {statistics.median(steps):.2f} / {max(steps):.2f}, "
              f"repeated/doubled {odd(speeds, 30)} of {len(steps)}, mean change of speed a frame {statistics.mean(change):.0f}, jumps {jumps}, "
              f"turn at most {max(turns):.0f}, repeated/doubled {odd(spins, 100)}")


def main() -> int:
    words = sys.argv[1:]
    options = {"--frames": "", "--set": "", "--from": ""}
    for name in options:
        if name in words:
            k = words.index(name)
            options[name] = words[k + 1]
            del words[k:k + 2]
    every = "--all" in words
    extra = [w for w in words if "=" in w or ":" in w]   # (poll:key:hold as run.py takes it, to pause)
    level, *rates = [w for w in words if w != "--all" and w not in extra]
    for rate in map(int, rates):
        if options["--from"]:
            report(Path(options["--from"]).read_text(errors="replace"), rate, every)
            continue
        frames = int(options["--frames"] or 11 * rate)
        name = f"movers-{options['--set']}{level}-{rate}"
        command = [sys.executable, "scripts/play/qs/run.py", name, level, "free", str(2 * frames + 400), f"OT_FRAME_RATE={rate}", f"OT_MOVER_TRACE={frames}", *extra]
        if options["--set"]:
            command.append(f"OT_LEVEL_SET={options['--set']}")
        done = subprocess.run(command, cwd=ROOT, check=False, capture_output=True, text=True)
        if "stop=" not in done.stdout:
            print(done.stdout[-500:], done.stderr[-500:])
        report((ROOT / f"build/play/qs/{name}/run.txt").read_text(errors="replace"), rate, every)
    return 0


if __name__ == "__main__":
    sys.exit(main())
