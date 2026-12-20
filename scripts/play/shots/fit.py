"""Shrink a picture before the agent reads it: a 4K screenshot costs ~5k tokens for the rest of a session, 1280 px wide ~1.5k.

    .tools/venv/bin/python scripts/play/shots/fit.py IN [IN ...] [--width 1280] [--box X0,Y0,X1,Y1] [--out DIR]

--box crops first (in the source's pixels), then the result is scaled down to --width (never up).
Writes DIR/<name>.png (default build/play/shots/fit/) and prints each path with its size.
"""

import argparse
import sys
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    sys.exit("fit.py needs Pillow: .tools/venv/bin/pip install pillow")

ROOT = Path(__file__).resolve().parents[3]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("inputs", nargs="+", type=Path)
    parser.add_argument("--width", type=int, default=1280)
    parser.add_argument("--box", help="X0,Y0,X1,Y1 crop in source pixels")
    parser.add_argument("--out", type=Path, default=ROOT / "build/play/shots/fit")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    for source in args.inputs:
        with Image.open(source) as opened:
            picture = opened.convert("RGB")
        if args.box:
            picture = picture.crop(tuple(int(v) for v in args.box.split(",")))
        if picture.width > args.width:
            height = round(picture.height * args.width / picture.width)
            picture = picture.resize((args.width, height), Image.Resampling.LANCZOS)
        target = args.out / (source.stem + ".png")
        picture.save(target, optimize=True)
        print(f"{target} {picture.width}x{picture.height}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
