"""linux_shots.py TAG NAME LEVEL FRAMES [VAR=value ...]: pictures of a Linux build laid out by intel.py's setup, on a lockstep clock, drawn by the processor (llvmpipe).

FRAMES: a comma list, e.g. 200,300,400 -> build/play/perf/shots/NAME/TAG/frame_NNNNN.png. Two builds' folders are compared with same_frames.py: a drawing speed-up that
must not move a pixel. A build against itself differs nowhere (film grain is off: its seed is the clock). About 10 s a run; four at once are fine,
but a build's first run alone: it unpacks the game's files into the build's folder."""

import os
import struct
import subprocess
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "scripts/play/perf"))
import intel

from tony.hal import video


def write_png(path: Path, width: int, height: int, bgra: bytes) -> None:
    """RGB with no line filter, which is what same_frames.py reads."""
    def chunk(tag: bytes, body: bytes) -> bytes:
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body) & 0xFFFFFFFF)

    rgb = bytearray(width * height * 3)
    rgb[0::3], rgb[1::3], rgb[2::3] = bgra[2::4], bgra[1::4], bgra[0::4]
    raw = b"".join(b"\0" + rgb[row * width * 3:(row + 1) * width * 3] for row in range(height))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 3)) + chunk(b"IEND", b""))


def main() -> None:
    tag, name, level, frames = sys.argv[1:5]
    target = intel.BASE / tag
    folder = ROOT / "build/play/perf/shots" / name / tag
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.glob("frame_*"):
        old.unlink()
    env = os.environ | {"SDL_VIDEODRIVER": "offscreen", "SDL_AUDIO_DRIVER": "dummy", "LIBGL_ALWAYS_SOFTWARE": "1", "GALLIUM_DRIVER": "llvmpipe", "LP_NUM_THREADS": "3",
                        "OT_QUICK_START": f"{level},1", "OT_QUICK_MODE": "single", "OT_UNLOCK": "levels,skaters,cheats", "OT_FRAME_RATE": "60", "OT_AUDIO": "off",
                        "OT_WINDOW_MODE": "windowed", "OT_WINDOW_SIZE": "876x492", "OT_ASPECT": "window", "OT_INTERNAL_RESOLUTION": "window", "OT_FOG_DISTANCE": "off",
                        "OT_DETAIL_DISTANCE": "max", "OT_VSYNC": "0", "OT_AUTOKICK": "2", "OT_PACING": "lockstep", "OT_VIDEO_DIR": str(folder), "OT_VIDEO_SHOTS": frames,
                        "OT_SPIKE_FRAMES": str(int(frames.split(",")[-1]) + 60)}
    env |= intel.LAPTOP | {"OT_FILM_GRAIN": "0"} | dict(pair.split("=", 1) for pair in sys.argv[5:])
    done = subprocess.run([str(target / "Build/opentony"), "--root", str(target), "--game-dir", str(target / "Data/Game")], env=env, cwd=target, capture_output=True, text=True,
                          errors="replace", timeout=300, check=False)
    (folder / "output.txt").write_text(done.stdout + done.stderr)
    for path in sorted(folder.glob("frame_*.ottx")):
        image = video.read_image(path)
        write_png(path.with_suffix(".png"), image.width, image.height, bytes(image.pixels))
        path.unlink()
    for path in folder.glob("frame_*.otvh"):   # the recorded stream of every frame: not wanted
        path.unlink()
    print(tag, name, "exit", done.returncode, len(list(folder.glob("frame_*.png"))), "frames")


if __name__ == "__main__":
    main()
