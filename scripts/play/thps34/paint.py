"""The paint of THPS3's and THPS4's levels (LevelInfo.paint in atmosphere.cpp), as shots/paint.py measures THPS2's, from skies.py's frames.

    .tools/venv/bin/python scripts/play/thps34/paint.py PREFIX [PREFIX ...]

Reads build/play/thps34/skies/<PREFIX>-<set>-<row>/*.png (skies.py with --looks hour=own, --ride and TAG <PREFIX>-<set>-<row>; the set thps2 for THPS2's open
levels, whose mean is the target). Prints each level's mean, its luma and the gain. A ride that stays in one dark corner misleads: look at the frames.
"""
import sys
from pathlib import Path

from PIL import Image

OUT = Path(__file__).resolve().parents[3] / "build/play/thps34/skies"


def luma(c: list[float]) -> float:
    return 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2]


def main() -> int:
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    samples: dict[str, list[list[float]]] = {}
    for prefix in sys.argv[1:]:
        for shot in sorted(OUT.glob(f"{prefix}-*-*/*.png")):
            picture = Image.open(shot).convert("RGB")
            w, h = picture.size
            for box in ((0, int(h * 0.55), int(w * 0.35), h), (int(w * 0.65), int(h * 0.55), w, h)):   # the ground, without the skater's columns
                pixel = picture.crop(box).resize((1, 1), Image.BOX).getpixel((0, 0))
                samples.setdefault(shot.parent.name[len(prefix) + 1:], []).append([v / 255 for v in pixel])
    means = {level: [sum(c) / len(c) for c in zip(*rows, strict=True)] for level, rows in samples.items()}
    own = [luma(m) for level, m in means.items() if level.startswith("thps2-")]
    if not own:
        print("no thps2 levels under the prefix: no target")
        return 1
    target = sum(own) / len(own)
    print(f"THPS2's levels' mean luma {target:.3f}")
    for level, m in sorted(means.items()):
        y = luma(m)
        gain = [min(1.6, max(0.7, (target / y) ** 0.7 * (y / c) ** 0.5)) for c in m]
        print(f"{level:8s} mean {m[0]:.3f} {m[1]:.3f} {m[2]:.3f} luma {y:.3f}   paint {{{gain[0]:.2f}f, {gain[1]:.2f}f, {gain[2]:.2f}f}}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
