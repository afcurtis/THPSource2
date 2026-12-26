"""cpu_ab.py ROUNDS NAME=FOLDER [NAME=FOLDER ...] [VAR=value ...]: builds timed against each other on the processor's side, New York with the laptop's look (3000+ draws a frame).

FOLDER: a copy of build/hooks/kits64's opentony_spike.exe and DLLs (perf/run.py KITS=), or build/hooks/kits64 itself. The turns alternate, one run at a time (about 15 s each), the
picture small so that llvmpipe takes little of the machine. Prints the game's update and drawing (the median of the half seconds with 3000+ draws a frame) of each run and their
means: only runs taken in turn compare, the PC's own speed moves by a fifth over ten minutes. Run nothing else meanwhile."""
import re
import subprocess
import sys
from pathlib import Path
from statistics import mean, median

ROOT = Path(__file__).resolve().parents[3]
SCENE = ["OT_FOG_DISTANCE=off", "OT_DETAIL_DISTANCE=max", "OT_AUTOKICK=2", "OT_FRAME_RATE=60", "OT_WINDOW_SIZE=192x108", "OT_ASPECT=window", "OT_INTERNAL_RESOLUTION=window",
         "OT_TEXTURE_FILTER=sharp", "OT_ATMOSPHERE=hour=21.25,weather=clear,intensity=0.4,wind=0.0,wet=0.6,cover=0.6,mist=0.40", "DELIVERIES=1700"]


def times(name: str, folder: str, extra: list[str]) -> tuple[float, float, int]:
    tag = f"ab-{name}"
    subprocess.run([sys.executable, str(ROOT / "scripts/play/perf/run.py"), tag, "3", "300", "-", *SCENE, f"KITS={folder}", *extra], cwd=ROOT, capture_output=True, check=False)
    update, drawing, draws = [], [], 0
    for line in (ROOT / f"build/play/perf/{tag}/run.txt").read_text(errors="replace").splitlines():
        if found := re.match(r"video: fps \d+ .*per frame: (\d+) draws", line):
            draws = int(found.group(1))
        found = re.match(r"video: frame split [\d.]+ ms \| game update ([\d.]+) .*?game drawing ([\d.]+)", line)
        if found and draws >= 3000:
            update.append(float(found.group(1)))
            drawing.append(float(found.group(2)))
    if not update:
        sys.exit(f"{tag}: no half second with 3000 draws (build/play/perf/{tag}/run.txt)")
    return median(update), median(drawing), len(update)


def main() -> None:
    rounds = int(sys.argv[1])
    pairs = [a.split("=", 1) for a in sys.argv[2:]]
    builds = [(name, value) for name, value in pairs if (ROOT / value).is_dir()]
    extra = [f"{name}={value}" for name, value in pairs if not (ROOT / value).is_dir()]
    seen: dict[str, list[tuple[float, float, int]]] = {name: [] for name, _ in builds}
    for turn in range(rounds):
        for name, folder in builds if turn % 2 == 0 else builds[::-1]:
            seen[name].append(times(name, folder, extra))
    first = None
    for name, runs in seen.items():
        update, drawing = mean(r[0] for r in runs), mean(r[1] for r in runs)
        first = first or (update, drawing)
        print(f"{name:10} update {update:5.2f} ({100 * (update / first[0] - 1):+5.1f}%)  drawing {drawing:5.2f} ({100 * (drawing / first[1] - 1):+5.1f}%) | "
              + "  ".join(f"{u:.2f}/{d:.2f} ({n})" for u, d, n in runs))


if __name__ == "__main__":
    main()
