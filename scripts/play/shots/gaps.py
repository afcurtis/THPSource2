"""The gap gates (src/runtime/gap_gates.hpp) in every level: a 64-bit quick start with OT_GAP_GATES=1 riding forward, the log's line of gaps and surfaces, a sheet of frames.

.tools/venv/bin/python scripts/play/shots/gaps.py [SET:ROW ...] [--frames 300,600,900] [--keys poll:key:hold,...] [--import DIR] [--tag T] [VAR=value ...]
  SET: thps2, thps1, thps3, thps4 (default: every level). DIR: a launcher import with THPS3 and THPS4 (default build/thps4-import).
  -> build/play/qs/gaps<T>-SET-ROW/, the sheet build/play/shots/gaps<T>.png (a row a level)
"""
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[3]
ROWS = {"thps2": range(10), "thps1": range(9), "thps3": range(9), "thps4": range(8)}


def option(name, default):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


def run(job):
    number, name, row, frames, keys, imported, tag, extra = job
    time.sleep(2.0 * (number % 4) if number < 4 else 0.5)
    run_name = f"gaps{tag}-{name}-{row}"
    folder = ROOT / "build/play/qs" / run_name
    env = ["OT_GAP_GATES=1", *([f"OT_LEVEL_SET={name}"] if name != "thps2" else []), *([f"OT_IMPORT_DIR=Z:{imported}"] if name in ("thps3", "thps4") else []), *extra]
    deliveries = str(max(frames) * 2 + 900)
    command = [sys.executable, str(ROOT / "scripts/play/qs/shots.py"), run_name, str(row), "free", deliveries, ",".join(map(str, frames)), *keys, *env]
    for _ in range(3):
        done = subprocess.run(command, capture_output=True, text=True, check=False)
        if "session:" in done.stdout and list(folder.glob("*.png")):
            break
        time.sleep(3)
    for old in folder.glob("*.otvh"):
        old.unlink()
    log = folder / "run.txt"
    text = log.read_text(errors="replace") if log.exists() else ""
    lines = [line for line in text.splitlines() if line.startswith(("gap gates:", "gap attack:"))]
    stop = next((line for line in text.splitlines() if "FATAL" in line or line.startswith("CRASH")), "")
    return name, row, lines, stop[:200], sorted(folder.glob("*.png"))


def main():
    frames = [int(x) for x in option("--frames", "300,600,900").split(",")]
    keys = option("--keys", "300:up:2000").split(",")
    imported, tag = Path(option("--import", str(ROOT / "build/thps4-import"))).resolve(), option("--tag", "")
    skip = {sys.argv.index(o) + 1 for o in ("--frames", "--keys", "--import", "--tag") if o in sys.argv}
    rest = [a for k, a in enumerate(sys.argv) if k > 0 and k not in skip and not a.startswith("--")]
    extra = [a for a in rest if "=" in a]
    levels = [(a.split(":")[0], int(a.split(":")[1])) for a in rest if "=" not in a] or [(s, r) for s, rows in ROWS.items() for r in rows]
    with ThreadPoolExecutor(4) as pool:
        done = list(pool.map(run, [(n, s, r, frames, keys, imported, tag, extra) for n, (s, r) in enumerate(levels)]))
    sheet = Image.new("RGB", (640 * len(frames), 480 * len(done)))
    pen = ImageDraw.Draw(sheet)
    for k, (name, row, lines, stop, pictures) in enumerate(done):
        print(f"{name}:{row}", " | ".join(lines) or "NO GAP LINE", stop)
        for j, path in enumerate(pictures[: len(frames)]):
            with Image.open(path) as picture:
                sheet.paste(picture.convert("RGB").resize((640, 480)), (640 * j, 480 * k))
        pen.text((8, 480 * k + 4), f"{name}:{row}", fill=(255, 255, 255))
    out = ROOT / f"build/play/shots/gaps{tag}.png"
    out.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out)
    print(out)


if __name__ == "__main__":
    main()
