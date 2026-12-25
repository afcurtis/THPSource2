"""intel_ab.py LEVEL ROUNDS SECONDS NAME=TAG[+VAR=value ...] NAME=TAG[...]: variants timed against each other on the Intel graphics (intel.py's builds and laptop look).

The same half seconds of play of every variant are compared (a faster build gets further in the same frames, so whole-run medians do not compare), the order turned round each
round, after a warm-up run that is thrown away. Drawn at 2628x1476 so that the graphics chip is the limit. 5 seconds and 2 rounds: about 40 s for two variants, 3% apart from
run to run; a skater standing still or 3 seconds was noise. AB_SIZE=WxH sets another size."""

import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]


def half_seconds(name: str, spec: str, level: str, seconds: float) -> list[float]:
    tag, *variables = spec.split("+")
    subprocess.run([sys.executable, str(ROOT / "scripts/play/perf/intel.py"), "run", tag, "--level", level, "--frames", str(int(seconds * 100)), "--label", f"ab-{name}",
                    f"OT_WINDOW_SIZE={os.environ.get('AB_SIZE', '2628x1476')}", "OT_FRAME_RATE=240", *variables], cwd=ROOT, capture_output=True, check=False)
    text = (ROOT / f"build/play/perf/intel/{tag}/ab-{name}.txt").read_text(errors="replace")
    return [float(x) for x in re.findall(r"frame split ([\d.]+) ms", text)][4:]   # past the load


def main() -> None:
    level, rounds, seconds = sys.argv[1], int(sys.argv[2]), float(sys.argv[3])
    variants = [tuple(a.split("=", 1)) for a in sys.argv[4:]]
    runs: dict[str, list[list[float]]] = {name: [] for name, _ in variants}
    half_seconds(*variants[0], level, seconds)
    for turn in range(rounds):
        for name, spec in variants if turn % 2 == 0 else variants[::-1]:
            runs[name].append(half_seconds(name, spec, level, seconds))
    common = min(len(run) for kept in runs.values() for run in kept)
    if common == 0:
        sys.exit("a run has no frame split lines: see build/play/perf/intel/TAG/ab-NAME.txt")
    first = 0.0
    for name, kept in runs.items():
        each = [sum(run[:common]) / common for run in kept]
        mean = sum(each) / len(each)
        first = first or mean
        print(f"level {level} {name:10} {mean:6.2f} ms {100 * (mean / first - 1):+6.1f}% | rounds {' '.join(f'{x:.2f}' for x in each)} | {common} half seconds")


if __name__ == "__main__":
    main()
