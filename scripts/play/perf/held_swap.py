"""held_swap.py TAG NAME [--level N] [--slow PERCENT] [--every SECONDS] STEP ... [VAR=value ...]: what a player does around the swap held on Mesa (docs/HAL.md "The held swap on Mesa").

A Linux build laid out by intel.py's setup, through zink in a window on an Xvfb display of its own, uncapped, so that the swaps are held. STEP by input poll: POLL:key:NAME (esc, enter, down, up,
left, right, retry, fullscreen, quit), or by seconds: SECONDS:size:WxH (the window resized from outside). What the window shows is kept every SECONDS as
build/play/perf/held/NAME/shot_NNN.png with its time in shots.txt; prints the stop, the share of late swaps and the longest time the shown picture stood still.
--slow needs slow_ab.sh's slow.so (run that once)."""

import argparse
import ctypes
import os
import re
import signal
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "scripts/play/perf"))
import intel
from PIL import Image

KEYS = {"esc": "01", "enter": "1c", "down": "d0", "up": "c8", "left": "cb", "right": "cd", "retry": "3e", "fullscreen": "3f", "quit": "40"}
HOTKEYS = {"OT_HOTKEY_RETRY": "62,0,0,0", "OT_HOTKEY_FULLSCREEN": "63,0,0,0", "OT_HOTKEY_QUIT": "64,0,0,0"}


class XImage(ctypes.Structure):
    _fields_ = [("width", ctypes.c_int), ("height", ctypes.c_int), ("xoffset", ctypes.c_int), ("format", ctypes.c_int), ("data", ctypes.c_void_p), ("byte_order", ctypes.c_int),
                ("unit", ctypes.c_int), ("bit_order", ctypes.c_int), ("pad", ctypes.c_int), ("depth", ctypes.c_int), ("line", ctypes.c_int)]


class Display:
    def __init__(self, name: str) -> None:
        self.x = ctypes.CDLL("libX11.so.6")
        for call, back in (("XOpenDisplay", ctypes.c_void_p), ("XDefaultRootWindow", ctypes.c_ulong), ("XGetImage", ctypes.POINTER(XImage))):
            getattr(self.x, call).restype = back
        self.display = ctypes.c_void_p(self.x.XOpenDisplay(name.encode()))
        self.root = ctypes.c_ulong(self.x.XDefaultRootWindow(self.display))

    def grab(self) -> Image.Image | None:
        found = self.x.XGetImage(self.display, self.root, 0, 0, 1280, 800, ctypes.c_ulong(0xFFFFFFFF), 2)
        if not found:
            return None
        image = found.contents
        picture = Image.frombytes("RGB", (image.width, image.height), ctypes.string_at(image.data, image.line * image.height), "raw", "BGRX", image.line)
        self.x.XFree(ctypes.c_void_p(image.data))
        self.x.XFree(found)
        return picture

    def resize(self, width: int, height: int) -> None:
        top, parent, kids, count = ctypes.c_ulong(), ctypes.c_ulong(), ctypes.POINTER(ctypes.c_ulong)(), ctypes.c_uint()
        self.x.XQueryTree(self.display, self.root, ctypes.byref(top), ctypes.byref(parent), ctypes.byref(kids), ctypes.byref(count))
        for index in range(count.value):
            self.x.XResizeWindow(self.display, ctypes.c_ulong(kids[index]), width, height)
        self.x.XFlush(self.display)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("tag")
    parser.add_argument("name")
    parser.add_argument("--level", type=int, default=3)
    parser.add_argument("--slow", type=int, default=0)
    parser.add_argument("--every", type=float, default=0.5)
    parser.add_argument("--display", type=int, default=77)
    parser.add_argument("--limit", type=float, default=90)
    parser.add_argument("steps", nargs="*")
    args = parser.parse_intermixed_args()
    target, folder = intel.BASE / args.tag, ROOT / "build/play/perf/held" / args.name
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.glob("shot_*.png"):
        old.unlink()
    steps = [step.split(":") for step in args.steps if "=" not in step]
    events = [(int(poll) + late, f"key {way} {KEYS[what]}") for poll, kind, what in steps if kind == "key" for late, way in ((0, "down"), (4, "up"))]
    (folder / "input.txt").write_text("".join(f"{poll} {event}\n" for poll, event in sorted(events)))
    sizes = [(float(at), *map(int, what.split("x"))) for at, kind, what in steps if kind == "size"]
    env = os.environ | {"SDL_AUDIO_DRIVER": "dummy", "OT_QUICK_START": f"{args.level},1", "OT_QUICK_MODE": "single", "OT_UNLOCK": "levels,skaters,cheats", "OT_FRAME_RATE": "240", "OT_AUDIO": "off",
                        "OT_WINDOW_MODE": "windowed", "OT_ASPECT": "window", "OT_INTERNAL_RESOLUTION": "window", "OT_FOG_DISTANCE": "off", "OT_DETAIL_DISTANCE": "max", "OT_VSYNC": "0",
                        "OT_FPS": "log", "OT_AUTOKICK": "2", "OT_INPUT_LOG": str(folder / "input.txt"), "DISPLAY": f":{args.display}"}
    env |= intel.ZINK | intel.LAPTOP | HOTKEYS | dict(step.split("=", 1) for step in args.steps if "=" in step)
    if args.slow:
        env |= {"LD_PRELOAD": str(ROOT / "build/play/perf/slow/slow.so"), "SLOW_AFTER": "0", "SLOW_SHARE": str(args.slow)}
    before = set((target / "Logs/runs").glob("*"))
    lines: list[str] = []
    with subprocess.Popen(["Xvfb", f":{args.display}", "-screen", "0", "1280x800x24"], stderr=subprocess.DEVNULL) as screen, (folder / "output.txt").open("w") as said:
        time.sleep(1)
        display = Display(f":{args.display}")
        with subprocess.Popen([str(target / "Build/opentony"), "--root", str(target), "--game-dir", str(target / "Data/Game")], env=env, cwd=target, stdout=said, stderr=subprocess.STDOUT,
                              start_new_session=True) as game:
            start = due = still_from = time.time()
            last, still, count = b"", (0.0, 0.0), 0
            while game.poll() is None and time.time() - start < args.limit:
                time.sleep(0.05)
                now = time.time()
                while sizes and now - start >= sizes[0][0]:
                    display.resize(*sizes[0][1:])
                    lines.append(f"{now - start:.2f} s: resized to {sizes.pop(0)[1:]}")
                picture = display.grab()
                if picture is None:
                    continue
                if picture.tobytes() != last:
                    last, still_from = picture.tobytes(), now
                still = max(still, (now - still_from, still_from - start))
                if now >= due:
                    picture.save(folder / f"shot_{count:03}.png")
                    lines.append(f"{now - start:.2f} s: shot_{count:03}")
                    count, due = count + 1, now + args.every
            hung = game.poll() is None
            if hung:
                os.killpg(game.pid, signal.SIGKILL)
            game.wait()
        took = time.time() - start
        screen.terminate()
    (folder / "shots.txt").write_text("\n".join(lines) + "\n")
    run = max(set((target / "Logs/runs").glob("*")) - before, key=lambda path: path.stat().st_mtime, default=None)
    text = (run / "run.txt").read_text(errors="replace") if run else ""
    (folder / "run.txt").write_text(text)
    late = [int(share) for share in re.findall(r"after the next update in (\d+)% of the frames", text)]
    print(f"{args.name}: {'HUNG, killed' if hung else 'exit ' + str(game.returncode)} {run.name if run else 'no run'} after {took:.1f} s | {count} pictures, longest still {still[0]:.2f} s at "
          f"{still[1]:.1f} s | late swaps by half second: {late}")


if __name__ == "__main__":
    main()
