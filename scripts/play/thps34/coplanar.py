"""Faces in one plane that flicker (PolishList2.md M3): pictures on the person's real GPU (`perf/windows_rig.sh`; under Wine llvmpipe hides most of it).

    export OT_TEST_INSTALL=<the test install>
    .tools/venv/bin/python scripts/play/thps34/coplanar.py run TAG thps2|thps3|thps4 ROW FIRST:LAST:STEP [--ride] [VAR=value ...]
    .tools/venv/bin/python scripts/play/thps34/coplanar.py paint TAG ...        yellow road paint a frame: least, median, most, mean change between frames
    .tools/venv/bin/python scripts/play/thps34/coplanar.py diff TAG_A TAG_B     pixels that differ, frame by frame (two builds, one scripted run)

run: a lockstep 60 fps quick start with the enhanced graphics, the skater left alone or (--ride) up held for polls 220..420; about 8 s, frames in RIG/shots/TAG. The
rig plays its own Build: copy build/hooks/kits64/opentony_standalone.dll and opentony_spike_video.dll there to try a build, `windows_rig.sh setup` puts the test
install's back. College's start lines: `run X thps4 0 60:130:2 OT_FREELOOK_FIXED=2048,0`, then `paint X` (before the fix 14.5% a frame, after 1.0%).
"""
from __future__ import annotations

import os
import shutil
import subprocess
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tony.hal import video

RIG = Path(os.environ.get("OT_TEST_INSTALL", ".")).resolve().parent / "diagtest"


def windows(path: Path) -> str:
    return subprocess.run(["wslpath", "-w", str(path)], capture_output=True, text=True, check=True).stdout.strip()


def rgb(path: Path) -> np.ndarray:
    image = video.read_image(path)
    words = np.frombuffer(image.pixels, np.uint32).reshape(image.height, image.width)
    return np.stack([((words & m) // (m & -m)).astype(np.int16) for m in image.masks[:3]], 2)


def run(tag: str, level_set: str, row: str, frames: str, extra: list[str]) -> int:
    ride = "--ride" in extra
    first, last, step = (int(n) for n in frames.split(":"))
    folder = RIG / "shots" / tag
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    script = RIG / "coplanar_input.txt"
    script.write_text("220 key down c8\n420 key up c8\n" if ride else "")
    env = [f"OT_QUICK_START={row},0", "OT_QUICK_MODE=", f"OT_IMPORT_DIR={windows(RIG / 'Data')}\\Imported", "OT_FRAME_RATE=60", "OT_PACING=lockstep",
           f"OT_INPUT_LOG={windows(script)}", f"OT_VIDEO_DIR={windows(folder)}", "OT_VIDEO_SHOTS=" + ",".join(map(str, range(first, last + 1, step))),
           f"OT_SPIKE_FRAMES={last + 50}", "OT_MSAA=8", "OT_SUPERSAMPLE=2", "OT_ALPHA_TO_COVERAGE=1", "OT_AMBIENT_OCCLUSION=high", "OT_PSX_COLOR=1",
           "OT_DETAIL_DISTANCE=max", "OT_FOV=adjust", "OT_HAZE=70", "OT_ATMOSPHERE=hour=own,weather=clear"]
    if level_set != "thps2":
        env.append(f"OT_LEVEL_SET={level_set}")
    env += [e for e in extra if "=" in e]
    code = subprocess.run(["bash", str(ROOT / "scripts/play/perf/windows_rig.sh"), "run", tag, *env], cwd=ROOT, check=False).returncode
    for sidecar in folder.glob("*.otvh"):
        sidecar.unlink()
    print(folder, len(list(folder.glob("*.ottx"))), "frames")
    return code


def paint(tag: str) -> None:
    counts = []
    for path in sorted((RIG / "shots" / tag).glob("*.ottx")):
        p = rgb(path)
        yellow = (p[:, :, 0] + p[:, :, 1]) // 2 - p[:, :, 2] > 18
        counts.append(int(yellow[int(len(p) * 0.38):].sum()))   # the ground, not the walls and the sky
    c = np.array(counts)
    print(f"{tag}: paint {c.min()} / {int(np.median(c))} / {c.max()} pixels, {100 * np.abs(np.diff(c)).mean() / max(np.median(c), 1):.1f}% change a frame")


def diff(a: str, b: str) -> None:
    changed = []
    for path in sorted((RIG / "shots" / a).glob("*.ottx")):
        other = RIG / "shots" / b / path.name
        if other.exists():
            changed.append((int(path.stem.split("_")[1]), int((np.abs(rgb(path) - rgb(other)).max(2) > 24).sum())))
    print(f"{a} / {b}: {len(changed)} frames, {sum(n > 0 for _, n in changed)} differ; the most:", sorted(changed, key=lambda q: -q[1])[:8])


def main() -> int:
    args = sys.argv[1:]
    if len(args) >= 5 and args[0] == "run":
        return run(args[1], args[2], args[3], args[4], args[5:])
    if len(args) >= 2 and args[0] == "paint":
        for tag in args[1:]:
            paint(tag)
        return 0
    if len(args) == 3 and args[0] == "diff":
        diff(args[1], args[2])
        return 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
