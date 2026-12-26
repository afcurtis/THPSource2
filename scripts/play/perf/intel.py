"""intel.py setup TAG | run TAG [--level N] [--frames N] [--look NAME] [--shots N,N..] [VAR=value ...] | compare TAG TAG ...: the Linux build timed on this PC's Intel graphics, from WSL.

Mesa's Direct3D 12 driver in WSL (`GALLIUM_DRIVER=d3d12`, adapter "Intel") runs GL on the integrated GPU with no monitor on it and no window (SDL's offscreen driver), and its timer
queries work: the weak GPU that the laptop players have, which the RTX rig (windows_rig.sh) cannot stand in for. `tony linux build` first; setup TAG lays that build out in
build/play/perf/intel/TAG (its game files hard links to build/linux-smoke's, made by `tony linux smoke`), so an old and a new build stay side by side.
--zink: through OpenGL on Vulkan, the driver path the Linux build takes on a laptop's Intel graphics (docs/LINUX.md), here on the processor (lavapipe) with a small picture, in a window on an Xvfb display: the
processor's cost of the driver, `video calls` + `swap` in the frame split, and the threads' own times; its GPU numbers mean nothing.
`GPU 0.00`: the frames came faster than the chip finishes them and no timer was ready; cap below what it reaches (`OT_FRAME_RATE=120`) to read the passes.
One run at a time: they share the GPU. The desktop's own use of the Intel GPU, if a monitor hangs on it, shows in the numbers; run A, B, A."""

import argparse
import os
import re
import shutil
import subprocess
import sys
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
BASE = ROOT / "build/play/perf/intel"
OFF = {"OT_MSAA": "0", "OT_ALPHA_TO_COVERAGE": "0", "OT_SUPERSAMPLE": "1"}
# the laptop player's settings (2026-12-25): 1752 x 984, every effect but ambient occlusion
LAPTOP = OFF | {"OT_HAZE": "70", "OT_FILM_GRAIN": "30", "OT_VIGNETTE": "50", "OT_GLOW": "5", "OT_SUN_SHAFTS": "5", "OT_AMBIENT_FX": "40", "OT_TEXTURE_FILTER": "sharp",
                "OT_ATMOSPHERE": "hour=21.25,weather=clear,intensity=0.4,wind=0.0,wet=0.6,cover=0.6,mist=0.40"}
ZINK = {"MESA_LOADER_DRIVER_OVERRIDE": "zink", "GALLIUM_DRIVER": "zink", "LIBGL_ALWAYS_SOFTWARE": "1", "VK_DRIVER_FILES": "/usr/share/vulkan/icd.d/lvp_icd.json", "LP_NUM_THREADS": "4",
        "OT_WINDOW_SIZE": "438x246", "SDL_VIDEODRIVER": "x11"}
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


def thread_times(pid: int) -> dict[str, float]:
    """Processor milliseconds so far by thread of the process and its children: the game's, Mesa's GL thread and driver thread, zink's own; the software renderer's left out."""
    times: dict[str, float] = {}
    for task in Path("/proc").glob("[0-9]*/task/[0-9]*"):
        try:
            if os.getpgid(int(task.parts[2])) != os.getpgid(pid) or "opentony" not in (task.parent.parent / "comm").read_text():
                continue
            name = (task / "comm").read_text().strip()
            spent = int((task / "schedstat").read_text().split()[0]) / 1e6
        except (OSError, ValueError, IndexError):
            continue   # it ended meanwhile
        kind = "GL" if ":gl" in name else "driver" if ":gdrv" in name else "zink" if name.startswith("z") or ":z" in name else "game" if task.name == task.parts[2] else ""
        if kind:
            times[kind] = times.get(kind, 0.0) + spent
    return times


def watch(game: "subprocess.Popen[str]", target: Path, before: set[Path]) -> list[tuple[int, dict[str, float]]]:
    """Until the game ends: at each FPS line of its log, the draws a frame and each thread's processor milliseconds a frame since the line before."""
    halves: list[tuple[int, dict[str, float]]] = []
    log, seen, last = None, 0, thread_times(game.pid)
    while game.poll() is None:
        time.sleep(0.01)
        if log is None:
            log = next((folder / "run.txt" for folder in (target / "Logs/runs").glob("*") if folder not in before and (folder / "run.txt").exists()), None)
            continue
        try:
            lines = re.findall(r"video: fps (\d+) .*?per frame: (\d+) draws", log.read_text(errors="replace"))
        except OSError:
            continue   # the folder is renamed as the run ends
        if len(lines) > seen:
            now = thread_times(game.pid)
            if len(lines) == seen + 1 and int(lines[-1][0]) > 0:
                frames = int(lines[-1][0]) / 2
                halves.append((int(lines[-1][1]), {kind: (spent - last.get(kind, 0.0)) / frames for kind, spent in now.items()}))
            seen, last = len(lines), now
    return halves


def show_threads(halves: list[tuple[int, dict[str, float]]], draws: int) -> None:
    heavy = [times for count, times in halves[4:] if count >= draws]
    if not heavy:
        print(f"no half second with {draws} draws")
        return
    kinds = ("game", "GL", "driver", "zink")
    mid = {kind: sorted(times.get(kind, 0.0) for times in heavy)[len(heavy) // 2] for kind in kinds}
    print(f"{'':12} processor ms a frame at {draws}+ draws ({len(heavy)} half seconds): " + ", ".join(f"{kind} {mid[kind]:.2f}" for kind in kinds) + f" | all {sum(mid.values()):.2f}")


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
    before = set((target / "Logs/runs").glob("*"))
    # a real window, on a display of its own: offscreen, zink never swaps, and the GPU timers' question waits for the drawing (8 ms of "video calls" that no player has)
    display = ["xvfb-run", "-a", "-s", "-screen 0 1280x800x24"] if args.zink else []
    with subprocess.Popen([*display, str(target / "Build/opentony"), "--root", str(target), "--game-dir", str(target / "Data/Game")], env=env, cwd=target, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, errors="replace") as game:
        said: list[str] = []
        reader = threading.Thread(target=lambda: said.extend(game.stdout or ()))
        reader.start()
        halves = watch(game, target, before)
        reader.join()
    done = "".join(said)
    runs = sorted((target / "Logs/runs").glob("*/run.txt"))
    text = runs[-1].read_text(errors="replace") if runs else done
    (target / f"{label}.txt").write_text(text)
    gpu = next((line for line in text.splitlines() if line.startswith("video: GPU")), "no GPU line")
    if ("zink" if args.zink else "Intel") not in gpu:
        print("NOT on the driver asked for:", gpu)
    if game.returncode:
        print("exit", game.returncode, done[-500:])
    show(args.tag, label)
    show_threads(halves, args.draws)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("what", choices=("setup", "run", "show"))
    parser.add_argument("tag")
    parser.add_argument("--level", type=int, default=7)
    parser.add_argument("--frames", type=int, default=1500)
    parser.add_argument("--look", default="laptop", choices=sorted(LOOKS))
    parser.add_argument("--label", default="")
    parser.add_argument("--draws", type=int, default=2500, help="the threads' times: only half seconds with this many draws a frame")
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
