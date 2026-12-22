"""A THPS3 or THPS4 level at hours and in weathers, a sheet (plans FixBatchDec22.md B4): the skater turns on the spot or rides, frames along the run.

    .tools/venv/bin/python scripts/play/thps34/skies.py thps3|thps4|thps2 ROW TAG [--looks "hour=own;hour=7;..."] [--frames 200,320,..] [--ride SEED]
                                                        [--pitch P] [--import DIR] [--width W] [VAR=value ...]

One run a look (OT_ATMOSPHERE's text; "class" is OT_SKY_CLASS=1 over hour=own: what the level draws as its sky, in magenta), one row of the sheet each; a column
a frame. The skater stands and turns left (the sky all round), or --ride rides boot.py's random keys. --pitch P looks up by P (12-bit angle, default 0x60).
Outputs: build/play/thps34/skies/TAG.png (and TAG/LOOK_FRAME.png whole). DIR defaults to build/thps4-import. A run is 20 to 60 s; runs go one after another.
"""
from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "scripts/play/thps1"))
from boot import keys_for  # thps1/boot.py

from tony.hooks import _wine_z_path

OUT = ROOT / "build/play/thps34/skies"


def main() -> int:
    args = sys.argv[1:]
    looks, frames, ride, pitch, imported, width, extra, pos = ["class", "hour=own"], [150, 210, 270, 330], None, 0x60, ROOT / "build/thps4-import", 480, [], []
    while args:
        a = args.pop(0)
        if a == "--looks":
            looks = args.pop(0).split(";")
        elif a == "--frames":
            frames = [int(f) for f in args.pop(0).split(",")]
        elif a == "--ride":
            ride = int(args.pop(0))
        elif a == "--pitch":
            pitch = int(args.pop(0), 0)
        elif a == "--import":
            imported = Path(args.pop(0)).resolve()
        elif a == "--width":
            width = int(args.pop(0))
        elif "=" in a:
            extra.append(a)
        else:
            pos.append(a)
    if len(pos) != 3:
        print(__doc__)
        return 2
    use_set, row, tag = pos
    folder = OUT / tag
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    deliveries = 2 * max(frames) + 400
    keys = [f"60:left:{deliveries}"] if ride is None else keys_for(ride, deliveries // 2)
    rows = []
    for k, look in enumerate(looks):
        env = ["OT_ATMOSPHERE=hour=own", "OT_SKY_CLASS=1"] if look == "class" else [f"OT_ATMOSPHERE={look}"]
        if use_set != "thps2":
            env += [f"OT_LEVEL_SET={use_set}", f"OT_IMPORT_DIR={_wine_z_path(imported)}"]
        name = f"skies-{tag}"
        subprocess.run([sys.executable, str(ROOT / "scripts/play/qs/shots.py"), name, row, "free", str(deliveries), ",".join(map(str, frames)), *keys, *env,
                        f"OT_FREELOOK_FIXED=0,{-pitch}", *extra], cwd=ROOT, capture_output=True, text=True, timeout=1500, check=False)
        source = ROOT / "build/play/qs" / name
        shutil.copy2(source / "run.txt", folder / f"{k}.txt")
        pictures = []
        for frame in frames:
            shot = source / f"frame_{frame:05d}.png"
            if shot.exists():
                shutil.move(shot, folder / f"{k}_{frame}.png")
                pictures.append(Image.open(folder / f"{k}_{frame}.png").convert("RGB"))
            else:
                print(f"{look}: no frame {frame}")
                pictures.append(None)
        rows.append(pictures)
        shutil.rmtree(source, ignore_errors=True)
    size = next((p.size for r in rows for p in r if p is not None), None)
    if size is None:
        return 1
    height = width * size[1] // size[0]
    sheet = Image.new("RGB", (width * len(frames), height * len(rows)))
    for y, pictures in enumerate(rows):
        for x, picture in enumerate(pictures):
            if picture is not None:
                sheet.paste(picture.resize((width, height), Image.LANCZOS), (x * width, y * height))
    sheet.save(OUT / f"{tag}.png")
    print(OUT / f"{tag}.png", "rows:", " | ".join(looks))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
