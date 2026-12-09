"""A headless quick start with keys by poll and pictures: python scripts/play/qs/shots.py NAME LEVEL MODE DELIVERIES SHOTS [poll:key:hold ...] [VAR=value ...]

MODE: free, single, speedrun, competition. SHOTS: frames as FIRST:LAST:STEP (or a comma list). Keys as in qs/run.py, or a DirectInput code
(0x48: numpad 8, the menus' Back, the Grind action, by default). Under xvfb with SDL video (32-bit build);
the frames go to build/qs/NAME/frame_NNNNN.png and the run's output to build/qs/NAME/run.txt. Prints the options:, challenge: lines and the stop."""

import os as _os; _os.makedirs(_os.path.expanduser("~/THPSource2/build/qs"), exist_ok=True)  # outputs stay in build/
import os
import sys
from pathlib import Path

sys.path.insert(0, os.path.expanduser("~/THPSource2"))
from tony import sdl3  # noqa: E402
from tony import standalone_boot as sb  # noqa: E402
from tony import standalone_warehouse as sw  # noqa: E402
from tony.hal import video  # noqa: E402
sb.set_arch(os.environ.get("OT_ARCH", "64"))   # the x86-64 build players run; OT_ARCH=32 for the 32-bit one

orig = sb.subprocess.run
sb.subprocess.run = lambda cmd, **kw: orig(["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24", *cmd], **kw)
name, level, mode, deliveries, shots = sys.argv[1], int(sys.argv[2]), sys.argv[3], int(sys.argv[4]), sys.argv[5]
if ":" in shots:
    first, last, step = (int(x) for x in shots.split(":"))
    frames = list(range(first, last + 1, step))
else:
    frames = [int(x) for x in shots.split(",")]
keys, extra = [], {}
for arg in sys.argv[6:]:
    if "=" in arg:
        k, v = arg.split("=", 1)
        extra[k] = v
    else:
        poll, key, hold = arg.split(":")
        keys.append({"poll": int(poll), "key": int(key, 0) if key[0].isdigit() else key, "hold": int(hold)})
out = Path(os.path.expanduser("~/THPSource2")) / "build/qs" / name
out.mkdir(parents=True, exist_ok=True)
for old in out.glob("frame_*"):
    old.unlink()
env = {"OT_QUICK_START": f"{level},0", "OT_QUICK_MODE": "" if mode == "free" else mode, "OT_VIDEO_DIR": sw._wine_z_path(out),
       "OT_VIDEO_SDL": sw._wine_z_path(sdl3.dll_path("x64" if sb.ARCH == 64 else "x86").parent) + "\\", "OT_VIDEO_SHOTS": ",".join(str(f) for f in frames)}
env.update(extra)
document = {"name": name, "deliveries": deliveries, "every": 2, "keys": keys, "masks": []}
finished, text = sb.run_standalone(f"qs-{name}", document, extra=env)
(out / "run.txt").write_text(text)
for path in sorted(out.glob("frame_*.ottx")):
    image = video.read_image(path)
    video.write_png(path.with_suffix(".png"), image.width, image.height, image.rgba())
    path.unlink()
for line in text.splitlines():
    if line.startswith(("challenge:", "options:")) or "FATAL" in line or line.startswith("CRASH") or "session:" in line:
        print(line[:300])
print(f"finished={finished} stop={sw.fatal_line(text)[:300]} pngs={len(list(out.glob('*.png')))}")
