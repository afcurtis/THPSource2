"""PNG frames side by side, halved: .tools/venv/bin/python scripts/play/thps1/sheet.py OUT.png COLUMNS IN.png [IN.png ...]

8-bit RGB or RGBA PNGs of one size (the frames qs/shots.py writes); no PIL needed. Each frame is halved (every other pixel) before it is placed."""
from __future__ import annotations

import struct
import sys
import zlib
from pathlib import Path


def read_png(path: str) -> tuple[int, int, bytearray]:
    data = Path(path).read_bytes()
    pos, idat, width = 8, b"", 0
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos : pos + 8])
        body = data[pos + 8 : pos + 8 + n]
        if kind == b"IHDR":
            width, height, depth, colour = struct.unpack(">IIBB", body[:10])
            assert depth == 8 and colour in (2, 6), (path, depth, colour)
            bpp = 3 if colour == 2 else 4
        elif kind == b"IDAT":
            idat += body
        pos += 12 + n
    raw = zlib.decompress(idat)
    stride = width * bpp
    out = bytearray(height * width * 3)
    prev = bytearray(stride)
    at = 0
    for y in range(height):
        f = raw[at]
        line = bytearray(raw[at + 1 : at + 1 + stride])
        at += 1 + stride
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if f == 1:
                line[i] = (line[i] + a) & 255
            elif f == 2:
                line[i] = (line[i] + b) & 255
            elif f == 3:
                line[i] = (line[i] + ((a + b) >> 1)) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        for x in range(width):
            out[(y * width + x) * 3 : (y * width + x) * 3 + 3] = line[x * bpp : x * bpp + 3]
        prev = line
    return width, height, out


def write_png(path: str, w: int, h: int, rgb: bytes) -> None:
    raw = b"".join(b"\0" + rgb[y * w * 3 : (y + 1) * w * 3] for y in range(h))
    chunk = lambda k, b: struct.pack(">I", len(b)) + k + b + struct.pack(">I", zlib.crc32(k + b) & 0xFFFFFFFF)
    Path(path).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def main() -> int:
    out, cols, paths = sys.argv[1], int(sys.argv[2]), sys.argv[3:]
    frames = [read_png(p) for p in paths]
    w, h = frames[0][0] // 2, frames[0][1] // 2
    rows = (len(frames) + cols - 1) // cols
    W, H = w * cols, h * rows
    canvas = bytearray(W * H * 3)
    for i, (fw, fh, px) in enumerate(frames):
        x0, y0 = (i % cols) * w, (i // cols) * h
        for y in range(h):
            for x in range(w):
                s = ((2 * y) * fw + 2 * x) * 3
                d = ((y0 + y) * W + x0 + x) * 3
                canvas[d : d + 3] = px[s : s + 3]
    write_png(out, W, H, bytes(canvas))
    print(out, W, "x", H)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
