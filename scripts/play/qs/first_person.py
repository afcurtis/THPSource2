"""First person (src/runtime/first_person.cpp) headless: python scripts/play/qs/first_person.py NAME LEVEL [--shots FIRST:LAST:STEP] [--columns N] STEP [STEP ...] [VAR=value ...]

STEPs are moves/moves.py's (to:, ride:, key:, hold:, wait:, from:), by poll; frames run about 50 ahead of the polls. The level starts on First person with the six views; OT_CAMERA=1 gives
another view for comparison. Writes the frames as one sheet, build/play/qs/fp-NAME/sheet.png (frame numbers in the corners), and what the skater did, run.txt."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(ROOT), str(ROOT / "scripts/play/moves")]
import moves
from PIL import Image, ImageDraw

from tony import sdl3
from tony import standalone_boot as sb
from tony import standalone_warehouse as sw
from tony.hal import video

args = sys.argv[1:]
name, first, last, step, columns = args.pop(0), 60, 900, 20, 6
if "--shots" in args:
    at = args.index("--shots")
    first, last, step = (int(v) for v in args[at + 1].split(":"))
    del args[at : at + 2]
if "--columns" in args:
    at = args.index("--columns")
    columns = int(args[at + 1])
    del args[at : at + 2]
out = ROOT / "build/play/qs" / f"fp-{name}"
out.mkdir(parents=True, exist_ok=True)
for old in out.glob("frame_*"):
    old.unlink()
real, plain = sb.subprocess.run, moves.run


def run(tag: str, polls: int, keys: list[dict], env: dict) -> str:
    env = {"OT_CAMERA_VIEWS": "1", "OT_CAMERA": "6", **env}
    if tag.endswith("-b"):
        env |= {"OT_VIDEO_DIR": sw._wine_z_path(out), "OT_VIDEO_SDL": sw._wine_z_path(sdl3.dll_path().parent.parent / "x64") + "\\",
                "OT_VIDEO_SHOTS": ",".join(str(f) for f in range(first, last + 1, step))}
        sb.subprocess.run = lambda cmd, **kw: real(["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24", *cmd], **kw)
    return plain(tag, polls, keys, env)


moves.run = run
sys.argv = ["moves.py", *args, "--name", f"fp-{name}"]
moves.main()
sb.subprocess.run = real
cells = []
for path in sorted(out.glob("frame_*.ottx")):
    image = video.read_image(path)
    video.write_png(path.with_suffix(".png"), image.width, image.height, image.rgba())
    path.unlink()
    picture = Image.open(path.with_suffix(".png")).convert("RGB")
    picture = picture.resize((256, picture.height * 256 // picture.width))
    ImageDraw.Draw(picture).text((4, 2), path.stem[6:].lstrip("0"), fill=(255, 255, 0))
    cells.append(picture)
if cells:
    sheet = Image.new("RGB", (columns * 256, (len(cells) + columns - 1) // columns * cells[0].height))
    for number, cell in enumerate(cells):
        sheet.paste(cell, (number % columns * 256, number // columns * cell.height))
    sheet.save(out / "sheet.png")
    print(len(cells), "frames,", out / "sheet.png")
