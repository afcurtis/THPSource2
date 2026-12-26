"""looks_ab.py gpu|cpu LEVEL TURNS LOOK [LOOK ...] [VAR=value ...]: what launcher options cost a weak PC, on one build (TAG=... in the environment, default the last set up as w0).

LOOK: enhanced (core/settings.cpp, apply_preset 0), least (Enhanced without its dear parts), or enhanced-PART[-PART...] with a PART left out of Enhanced: ao, light (haze, grain, vignette, glow, sun rays), mist (and dust),
lamps (Enhanced night lighting), msaa, fog150, fog275, fog500 (the game's fog in place of none). gpu: intel.py on this PC's Intel graphics at 2628 x 1476 with the graphics chip the limit: read `frame`.
cpu: through zink with the processor held slow (slow_ab.sh's SLOW=87), 60 fps cap: read `busy` (update + drawing + video calls), `frame` and `draws`. Night with snow. Every look is compared over
the same half seconds of play, those in which the first look drew 3000 or more. Turns go back and forth. About 12 s a run."""

import os
import re
import statistics
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
TAG = os.environ.get("TAG", "w0")
SKY = "hour=21.25,weather=snow,intensity=0.4,wind=0.0,wet=0.6,cover=0.6"
NO_LIGHT = {"OT_HAZE": "", "OT_FILM_GRAIN": "", "OT_VIGNETTE": "", "OT_GLOW": "", "OT_SUN_SHAFTS": ""}
NO_MIST = {"OT_AMBIENT_FX": "", "OT_ATMOSPHERE": SKY}
ENHANCED = {"OT_AMBIENT_OCCLUSION": "high", "OT_MSAA": "2", "OT_ALPHA_TO_COVERAGE": "1", "OT_TEXTURE_FILTER": "smooth", "OT_ANISOTROPY": "16", "OT_HUD_FILTER": "sharp",
            "OT_ATMOSPHERE": SKY + ",mist=0.40"}   # the rest: intel.py's laptop look
PARTS = {"ao": {"OT_AMBIENT_OCCLUSION": "off"}, "light": NO_LIGHT, "mist": NO_MIST, "lamps": {"OT_NIGHT_LIGHTS": "0"}, "msaa": {"OT_MSAA": "0", "OT_ALPHA_TO_COVERAGE": "0"},
         "fog150": {"OT_FOG_DISTANCE": "150", "OT_DETAIL_DISTANCE": "100"}, "fog275": {"OT_FOG_DISTANCE": "275"}, "fog500": {"OT_FOG_DISTANCE": "500"}}
LOOKS = {"enhanced": [], "least": ["ao", "light", "mist", "msaa", "fog150"]}
SLOW = ROOT / "build/play/perf/slow/slow.so"


def variables(look: str) -> dict[str, str]:
    found = dict(ENHANCED)
    for part in LOOKS[look] if look in LOOKS else look.split("-")[1:]:
        found |= PARTS[part]
    return found


def play(kind: str, level: str, look: str, extra: list[str]) -> list[dict[str, float]]:
    how = ["--frames", "900", "OT_WINDOW_SIZE=2628x1476", "OT_FRAME_RATE=240"] if kind == "gpu" else [
        "--zink", "--frames", "620", f"LD_PRELOAD={SLOW}", "LP_NUM_THREADS=8", "SLOW_AFTER=4", "SLOW_SHARE=87", "OT_FRAME_RATE=60"]
    subprocess.run([sys.executable, str(ROOT / "scripts/play/perf/intel.py"), "run", TAG, "--level", level, "--label", f"look-{kind}", *how,
                    *(f"{key}={text}" for key, text in variables(look).items()), *extra], cwd=ROOT, capture_output=True, check=False)
    text = (ROOT / f"build/play/perf/intel/{TAG}/look-{kind}.txt").read_text(errors="replace")
    rows = []
    for draws, frame, update, wait, drawing, video, swap, chip in re.findall(
            r"per frame: (\d+) draws.*?frame split ([\d.]+) ms \| game update ([\d.]+) \(frame limiter wait ([\d.]+)\), game drawing ([\d.]+) \| video calls ([\d.]+).*?swap ([\d.]+).*?GPU ([\d.]+)", text, re.DOTALL):
        rows.append({"draws": float(draws), "frame": float(frame), "busy": float(update) + float(drawing) + float(video), "update": float(update), "drawing": float(drawing),
                     "video": float(video), "swap": float(swap), "wait": float(wait), "gpu": float(chip)})
    return rows


def main() -> None:
    kind, level, turns = sys.argv[1], sys.argv[2], int(sys.argv[3])
    looks, extra = [a for a in sys.argv[4:] if "=" not in a], [a for a in sys.argv[4:] if "=" in a]
    runs: dict[str, list[list[dict[str, float]]]] = {look: [] for look in looks}
    for turn in range(turns):
        for look in looks if turn % 2 == 0 else looks[::-1]:
            runs[look].append(play(kind, level, look, extra))
    last = min(len(run) for kept in runs.values() for run in kept)
    spots = [k for k in range(4 if kind == "gpu" else 8, last) if statistics.median(run[k]["draws"] for run in runs[looks[0]]) >= 3000]
    if not spots:
        sys.exit(f"no half second to compare: {[len(run) for kept in runs.values() for run in kept]}")
    for look, kept in runs.items():
        middle = [{name: statistics.median(run[k][name] for k in spots) for name in run[0]} for run in kept]
        print(f"{kind} level {level} {look:16} n{len(spots):2} | " + " | ".join(" ".join(f"{name} {value:.2f}" if name != "draws" else f"draws {value:.0f}" for name, value in one.items()) for one in middle), flush=True)


if __name__ == "__main__":
    main()
