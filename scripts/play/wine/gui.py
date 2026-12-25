"""A Windows program on a screen of its own, used as a player does (mouse, keys, files dropped on it) and pictured: no input script, so what only a live run does is there too.

    .tools/venv/bin/python scripts/play/wine/gui.py K OUT STEP [STEP ...] [VAR=value ...] -- PROGRAM.exe [ARGS]

K: the wine prefix (.tools/wineprefix-head-w0K) and the screen's number; OUT: the folder of the pictures and of program.log. STEPS, in order:
    wait:SECONDS        shot:NAME           NAME.png of the whole screen (1600x1200, or SCREEN=WxH)
    move:X,Y            click:X,Y           with the left button
    key:NAME[:SECONDS]  an X key name (Return, Escape, Up, a), held that long (default 0.12)
    text:TEXT           typed (letters, digits and \\ : . _ - space)
    until:FILE:TEXT[:SECONDS]   until a file matching the glob FILE holds TEXT (default 60 s; says so when it does not)
    follow:FILE         more steps from FILE, a line each as they are appended, to a line "end"; "done N" is printed after the N-th
Ends the program it started and its screen."""

import ctypes
import glob
import os
import re
import signal
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[3]
X, T = ctypes.CDLL("libX11.so.6"), ctypes.CDLL("libXtst.so.6")
UL, I, P = ctypes.c_ulong, ctypes.c_int, ctypes.c_void_p


def declare(lib, name, result, *arguments):
    f = getattr(lib, name)
    f.restype, f.argtypes = result, arguments
    return f


open_display = declare(X, "XOpenDisplay", P, ctypes.c_char_p)
root_window = declare(X, "XDefaultRootWindow", UL, P)
flush = declare(X, "XSync", I, P, I)
keysym = declare(X, "XStringToKeysym", UL, ctypes.c_char_p)
keycode = declare(X, "XKeysymToKeycode", ctypes.c_ubyte, P, UL)
fake_key = declare(T, "XTestFakeKeyEvent", I, P, ctypes.c_uint, I, UL)
fake_button = declare(T, "XTestFakeButtonEvent", I, P, ctypes.c_uint, I, UL)
fake_motion = declare(T, "XTestFakeMotionEvent", I, P, I, I, I, UL)
SIGNS = {"\\": ("backslash", 0), ":": ("semicolon", 1), ".": ("period", 0), "_": ("minus", 1), "-": ("minus", 0), " ": ("space", 0)}


class Screen:
    def __init__(self, display, folder):
        self.d, self.folder = open_display(display.encode()), folder
        self.root = root_window(self.d)

    def shot(self, path):
        data = (self.folder / "Xvfb_screen0").read_bytes()
        head = struct.unpack(">25I", data[:100])
        w, h, line, start = head[4], head[5], head[12], head[0] + head[19] * 12
        Image.frombuffer("RGB", (w, h), data[start:], "raw", "BGRX", line, 1).save(path)

    def move(self, x, y):
        fake_motion(self.d, -1, x, y, 0)
        flush(self.d, 0)

    def click(self, x, y):
        self.move(x - 3, y)
        time.sleep(0.1)
        self.move(x, y)
        time.sleep(0.25)
        for down in (1, 0):
            fake_button(self.d, 1, down, 0)
            flush(self.d, 0)
            time.sleep(0.12)

    def key(self, name, hold=0.12, shift=0):
        code, with_shift = keycode(self.d, keysym(name.encode())), keycode(self.d, keysym(b"Shift_L"))
        if shift:
            fake_key(self.d, with_shift, 1, 0)
        for down in (1, 0):
            fake_key(self.d, code, down, 0)
            flush(self.d, 0)
            time.sleep(hold if down else 0.05)
        if shift:
            fake_key(self.d, with_shift, 0, 0)
            flush(self.d, 0)


def every(steps, program):
    """The steps, those of a followed file among them"""
    for step in steps:
        if not step.startswith("follow:"):
            yield step
            continue
        file, done = Path(step[7:]), 0
        while program.poll() is None:
            lines = file.read_text().splitlines() if file.exists() else []
            for line in lines[done:]:
                if line == "end":
                    return
                yield line
                done += 1
                print("done", done, flush=True)
            time.sleep(0.1)


def main() -> int:
    at = sys.argv.index("--")
    k, out, *steps = sys.argv[1:at]
    out = Path(out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    env = {**os.environ, "WINEPREFIX": str(ROOT / f".tools/wineprefix-head-w0{k}"), "WINEDEBUG": "-all", "DISPLAY": f":{70 + int(k)}"}
    env.pop("WAYLAND_DISPLAY", None)
    size = "1600x1200"
    for step in [s for s in steps if re.match(r"[A-Z_0-9]+=", s)]:
        steps.remove(step)
        name, value = step.split("=", 1)
        if name == "SCREEN":
            size = value
        else:
            env[name] = value
    folder = Path(tempfile.mkdtemp(prefix="gui"))
    server = subprocess.Popen(["Xvfb", env["DISPLAY"], "-ac", "-screen", "0", size + "x24", "-fbdir", str(folder)], stderr=subprocess.DEVNULL)
    time.sleep(1)
    with open(out / "program.log", "w") as log:
        program = subprocess.Popen(["wine", *sys.argv[at + 1 :]], env=env, stdout=log, stderr=log, start_new_session=True)
        try:
            screen = Screen(env["DISPLAY"], folder)
            for step in every(steps, program):
                what, _, rest = step.partition(":")
                if what == "wait":
                    time.sleep(float(rest))
                elif what == "shot":
                    screen.shot(out / f"{rest}.png")
                elif what in ("move", "click"):
                    getattr(screen, what)(*(int(v) for v in rest.split(",")))
                elif what == "key":
                    name, _, hold = rest.partition(":")
                    screen.key(name, float(hold or 0.12))
                elif what == "text":
                    for c in rest:
                        name, shift = SIGNS.get(c, (c, int(c.isupper())))
                        screen.key(name, 0.03, shift)
                elif what == "until":
                    file, text, *most = rest.split(":")
                    end = time.time() + float(most[0] if most else 60)
                    while not any(text in Path(f).read_text(errors="replace") for f in glob.glob(file)):
                        if time.time() > end or program.poll() is not None:
                            print(f"NOT SEEN: {text}")
                            break
                        time.sleep(0.25)
                else:
                    print("unknown step", step)
        finally:
            subprocess.run(["wineserver", "-k"], env=env, check=False)   # this prefix's programs alone
            time.sleep(0.5)
            if program.poll() is None:
                os.killpg(program.pid, signal.SIGKILL)
            server.terminate()
            server.wait()
            for f in folder.glob("*"):
                f.unlink()
            folder.rmdir()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
