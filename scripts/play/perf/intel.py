"""intel.py setup TAG | run TAG [--level N] [--frames N] [--look NAME] [--shots N,N..] [VAR=value ...] | compare TAG TAG ...: the Linux build timed on this PC's Intel graphics, from WSL.

Mesa's Direct3D 12 driver in WSL (`GALLIUM_DRIVER=d3d12`, adapter "Intel") runs GL on the integrated GPU with no monitor on it and no window (SDL's offscreen driver), and its timer
queries work: the weak GPU that the laptop players have, which the RTX rig (windows_rig.sh) cannot stand in for. `tony linux build` first; setup TAG lays that build out in
build/play/perf/intel/TAG (its game files hard links to build/linux-smoke's, made by `tony linux smoke`), so an old and a new build stay side by side.
--zink: through OpenGL on Vulkan, the driver path the Linux build takes on a laptop's Intel graphics (docs/LINUX.md), here on the processor (lavapipe) with a small picture: the
processor's cost of the driver, `video calls` in the frame split; its GPU numbers mean nothing.
`GPU 0.00`: the frames came faster than the chip finishes them and no timer was ready; cap below what it reaches (`OT_FRAME_RATE=120`) to read the passes.
One run at a time: they share the GPU. The desktop's own use of the Intel GPU, if a monitor hangs on it, shows in the numbers; run A, B, A."""

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
BASE = ROOT / "build/play/perf/intel"
OFF = {"OT_MSAA": "0", "OT_ALPHA_TO_COVERAGE": "0", "OT_SUPERSAMPLE": "1"}
# the laptop player's settings (2026-12-25): 1752 x 984, every effect but ambient occlusion
LAPTOP = OFF | {"OT_HAZE": "70", "OT_FILM_GRAIN": "30", "OT_VIGNETTE": "50", "OT_GLOW": "5", "OT_SUN_SHAFTS": "5", "OT_AMBIENT_FX": "40", "OT_TEXTURE_FILTER": "sharp",
                "OT_ATMOSPHERE": "hour=21.25,weather=clear,intensity=0.4,wind=0.0,wet=0.6,cover=0.6,mist=0.40"}
ZINK = {"MESA_LOADER_DRIVER_OVERRIDE": "zink", "GALLIUM_DRIVER": "zink", "LIBGL_ALWAYS_SOFTWARE": "1", "VK_DRIVER_FILES": "/usr/share/vulkan/icd.d/lvp_icd.json", "LP_NUM_THREADS": "4",
        "OT_WINDOW_SIZE": "438x246"}
LOOKS = {"laptop": LAPTOP, "plain": OFF, "nofx": OFF | {"OT_ATMOSPHERE": LAPTOP["OT_ATMOSPHERE"], "OT_TEXTURE_FILTER": "sharp"}}


def setup(tag: str) -> None:
    from tony import release
    target = BASE / tag
    release.install(release.LINUX, target, None)
    if not (target / "Data/Game/THawk2.exe").exists():
        shutil.copytree(ROOT / "build/linux-smoke/Data/Game", target / "Data/Game", copy_function=os.link, dirs_exist_ok=True)
    print((target / "Build/build_info.txt").read_text().splitlines()[0])


def rows(tag: str, label: str) -> list[tuple[float, ...]]:
    text = (BASE / tag / f"{label}.txt").read_text(errors="replace")
    found = re.findall(r"frame split ([\d.]+) ms .*?video calls ([\d.]+).*?GPU ([\d.]+) \(ambient occlusion ([\d.]+), present ([\d.]+)", text)
    return [tuple(map(float, r)) for r in found][6:]   # past the load


def show(tag: str, label: str) -> None:
    data = rows(tag, label)
    if not data:
        print(tag, label, "no frame split lines")
        return
    mid = [sorted(r[i] for r in data)[len(data) // 2] for i in range(5)]
    print(f"{tag:12} {label:16} {len(data):3} half seconds | frame {mid[0]:6.2f} | GPU {mid[2]:6.2f} (max {max(r[2] for r in data):6.2f}): world {mid[2] - mid[3] - mid[4]:6.2f}, "
          f"full-screen {mid[3]:5.2f}, present {mid[4]:5.2f} | video calls {mid[1]:5.2f}")


def run(args: argparse.Namespace) -> None:
    target = BASE / args.tag
    label = args.label or f"{args.look}-{args.level}"
    env = os.environ | {"GALLIUM_DRIVER": "d3d12", "MESA_D3D12_DEFAULT_ADAPTER_NAME": "Intel", "SDL_VIDEODRIVER": "offscreen", "SDL_AUDIO_DRIVER": "dummy",
                        "OT_QUICK_START": f"{args.level},1", "OT_QUICK_MODE": "single", "OT_UNLOCK": "levels,skaters,cheats", "OT_FRAME_RATE": "60", "OT_AUDIO": "off",
                        "OT_WINDOW_MODE": "windowed", "OT_WINDOW_SIZE": "1752x984", "OT_ASPECT": "window", "OT_INTERNAL_RESOLUTION": "window", "OT_FOG_DISTANCE": "off",
                        "OT_DETAIL_DISTANCE": "max", "OT_VSYNC": "0", "OT_FPS": "log", "OT_SPIKE_FRAMES": str(args.frames), "OT_AUTOKICK": "2"}
    env |= (ZINK if args.zink else {}) | LOOKS[args.look] | dict(pair.split("=", 1) for pair in args.var)
    if args.script:
        env["OT_INPUT_LOG"] = str(args.script.resolve())
    done = subprocess.run([str(target / "Build/opentony"), "--root", str(target), "--game-dir", str(target / "Data/Game")], env=env, cwd=target, capture_output=True, text=True,
                          errors="replace", timeout=400, check=False)
    runs = sorted((target / "Logs/runs").glob("*/run.txt"))
    text = runs[-1].read_text(errors="replace") if runs else done.stdout + done.stderr
    (target / f"{label}.txt").write_text(text)
    gpu = next((line for line in text.splitlines() if line.startswith("video: GPU")), "no GPU line")
    if ("zink" if args.zink else "Intel") not in gpu:
        print("NOT on the driver asked for:", gpu)
    if done.returncode:
        print("exit", done.returncode, (done.stdout + done.stderr)[-500:])
    show(args.tag, label)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("what", choices=("setup", "run", "show"))
    parser.add_argument("tag")
    parser.add_argument("--level", type=int, default=7)
    parser.add_argument("--frames", type=int, default=1500)
    parser.add_argument("--look", default="laptop", choices=sorted(LOOKS))
    parser.add_argument("--label", default="")
    parser.add_argument("--script", type=Path)
    parser.add_argument("--zink", action="store_true")
    parser.add_argument("var", nargs="*")
    args = parser.parse_intermixed_args()
    if args.what == "setup":
        setup(args.tag)
    elif args.what == "run":
        run(args)
    else:
        for path in sorted((BASE / args.tag).glob("*-*.txt")):
            show(args.tag, path.stem)


if __name__ == "__main__":
    main()
