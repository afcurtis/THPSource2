"""The golf cart driven headless by a script (plans golfcart.md): python scripts/play/qs/kart.py NAME LEVEL POLLS [poll:control:value ...] [--shots F,F,...|FIRST:LAST:STEP] [--every N] [VAR=value ...]

A Free Skate quick start on LEVEL with OT_RIDE=kart. Controls (held until changed): gas, brake 0..1; steer -1 (left) .. 1; pitch -1 (the stick up) .. 1; hand, boost, hop,
reset, horn, select, start 0 or 1; lookx, looky -1..1 the right stick; or a key by its DirectInput code (0x01 Esc, 0x1c Enter, 0xc8 0xd0 0xcb 0xcd the arrows). A play frame is one poll once the level runs (its start is near poll 60); a frame number trails its poll by 50 to 100. Prints the `ride:` lines
(every Nth, default 30), the stop, and with --shots writes the frames and one sheet of them: build/play/qs/kart-NAME/ (run.txt, frame_NNNNN.png, sheet.png)."""

import os
import sys
from pathlib import Path

ROOT = Path(os.path.expanduser("~/THPSource2"))
sys.path.insert(0, str(ROOT))
from tony import sdl3
from tony import standalone_boot as sb
from tony import standalone_warehouse as sw
from tony.hal import video

AXES = {"steer": (0, 32767), "pitch": (1, 32767), "brake": (4, 32767), "gas": (5, 32767), "lookx": (2, 32767), "looky": (3, 32767)}
BUTTONS = {"hand": 0, "hop": 1, "horn": 2, "reset": 3, "boost": 10}
KEYS = {"select": "18", "start": "01"}   # (a pad's Back and Start are bound by opentony.exe, bind_pad_pause, which this harness does not start: the camera and pause keys)

sb.set_arch(os.environ.get("OT_ARCH", "64"))
name, level, polls = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
lines, extra, shots, every = ["0 pad axis 5 0"], {}, [], 30
rest = iter(sys.argv[4:])
for arg in rest:
    if arg == "--shots":
        text = next(rest)
        if ":" in text:
            first, last, step = (int(x) for x in text.split(":"))
            shots = list(range(first, last + 1, step))
        else:
            shots = [int(x) for x in text.split(",")]
    elif arg == "--every":
        every = int(next(rest))
    elif "=" in arg:
        key, value = arg.split("=", 1)
        extra[key] = value
    else:
        poll, control, value = arg.split(":")
        if control in AXES:
            axis, most = AXES[control]
            lines.append(f"{poll} pad axis {axis} {int(float(value) * most)}")
        elif control in KEYS:
            lines.append(f"{poll} key {'down' if float(value) else 'up'} {KEYS[control]}")
        elif control.startswith("0x"):
            lines.append(f"{poll} key {'down' if float(value) else 'up'} {int(control, 0):02x}")
        else:
            lines.append(f"{poll} pad {'down' if float(value) else 'up'} {BUTTONS[control]}")
lines.sort(key=lambda line: int(line.split()[0]))
out = ROOT / "build/play/qs" / f"kart-{name}"
out.mkdir(parents=True, exist_ok=True)
for old in [*out.glob("frame_*"), *out.glob("sheet.png")]:
    old.unlink()
(out / "input.txt").write_text("\n".join(lines) + "\n")
env = {"OT_QUICK_START": f"{level},0", "OT_QUICK_MODE": "", "OT_RIDE": "kart", "OT_RIDE_TRACE": "1", "OT_INPUT_LOG": sw._wine_z_path(out / "input.txt")}
if shots:
    orig = sb.subprocess.run
    sb.subprocess.run = lambda cmd, **kw: orig(["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24", *cmd], **kw)
    env.update({"OT_VIDEO_DIR": sw._wine_z_path(out), "OT_VIDEO_SDL": sw._wine_z_path(sdl3.dll_path("x64" if sb.ARCH == 64 else "x86").parent) + "\\",
                "OT_VIDEO_SHOTS": ",".join(str(f) for f in shots)})
env.update(extra)
# (a run's length is counted in deliveries: about two a poll)
finished, text = sb.run_standalone(f"kart-{name}", {"name": name, "deliveries": polls * 2, "every": 2, "keys": [], "masks": []}, extra=env)
(out / "run.txt").write_text(text)
ride = [line for line in text.splitlines() if line.startswith("ride: ")]
for number, line in enumerate(ride):
    if number % every == 0:
        print(line[6:230])
for line in text.splitlines():
    if line.startswith(("CRASH", "options: ride")) or "FATAL" in line:
        print(line[:300])
print(f"finished={finished} stop={sw.fatal_line(text)[:300]} ride lines={len(ride)}")
if shots:
    from PIL import Image

    pictures = []
    for path in sorted(out.glob("frame_*.ottx")):
        image = video.read_image(path)
        video.write_png(path.with_suffix(".png"), image.width, image.height, image.rgba())
        path.unlink()
        pictures.append(Image.open(path.with_suffix(".png")).convert("RGB"))
    if pictures:
        width = 426
        small = [p.resize((width, p.height * width // p.width)) for p in pictures]
        columns = min(3, len(small))
        sheet = Image.new("RGB", (columns * width, (len(small) + columns - 1) // columns * small[0].height))
        for number, p in enumerate(small):
            sheet.paste(p, (number % columns * width, number // columns * small[0].height))
        sheet.save(out / "sheet.png")
        print(out / "sheet.png")
