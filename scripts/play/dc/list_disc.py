"""Every file of a THPS1 Dreamcast disc with its size and SHA-256, read without the launcher's code: what launcher_core_test's OPENTONY_DC_DISCS check compares with.

    .tools/venv/bin/python scripts/play/dc/list_disc.py DISC.gdi|DISC.chd OUT.sha256 [--unpack FOLDER]

A .chd's FLAC hunks are not read here (zlib and LZMA only): a file with one gets "-" for its hash and the sectors go to stderr. The .gdi's files are unpacked by 7-Zip.
"""

import argparse
import bisect
import hashlib
import lzma
import shlex
import struct
import sys
import zlib
from pathlib import Path

FRAME = 2448


class Gdi:
    def __init__(self, path):
        self.tracks = []
        for line in Path(path).read_text().splitlines()[1:]:
            w = shlex.split(line)
            if len(w) >= 5 and w[2] == "4":
                f = Path(path).parent / w[4]
                self.tracks.append((int(w[1]), f.stat().st_size // int(w[3]), int(w[3]), open(f, "rb")))  # noqa: SIM115

    def sector(self, lba):
        for start, count, size, f in self.tracks:
            if start <= lba < start + count:
                f.seek((lba - start) * size + (16 if size == 2352 else 0))
                return f.read(2048)
        raise ValueError(f"sector {lba} is in no data track")


class Chd:
    def __init__(self, path):
        self.f = open(path, "rb")  # noqa: SIM115
        h = self.f.read(124)
        self.codecs = [h[16 + 4 * k : 20 + 4 * k] for k in range(4)]
        self.logical, self.map_at, meta = struct.unpack(">QQQ", h[32:56])
        self.hunk, _ = struct.unpack(">II", h[56:64])
        self.read_map()
        self.tracks = []
        lba = frame = 0
        while meta:
            self.f.seek(meta)
            tag, size, meta = struct.unpack(">4sIQ", self.f.read(16))
            text = self.f.read(size & 0xFFFFFF).rstrip(b"\0").decode()
            if tag == b"CHGD":
                print(text, "lba", lba, "frame", frame, file=sys.stderr)
                t = dict(p.split(":") for p in text.split())
                n = int(t["FRAMES"])
                if t["TYPE"] != "AUDIO":
                    self.tracks.append((lba, n, frame))
                lba += n
                frame += (n + 3) // 4 * 4
        self.cache = (-1, b"")

    def read_map(self):
        self.f.seek(self.map_at)
        h = self.f.read(16)
        size, at = struct.unpack(">I", h[:4])[0], int.from_bytes(h[4:10], "big")
        lbits, sbits = h[12], h[13]
        data = self.f.read(size)
        bits, total, pos = int.from_bytes(data, "big"), size * 8, 0
        text = bin(bits)[2:].zfill(total)

        def take(n):
            nonlocal pos
            v = int(text[pos : pos + n], 2) if n else 0
            pos += n
            return v

        lengths = []
        while len(lengths) < 16:
            n = take(4)
            if n != 1:
                lengths.append(n)
                continue
            n = take(4)
            lengths += [1] if n == 1 else [n] * (take(4) + 3)
        codes, start = {}, 0
        for length in range(8, 0, -1):
            code = start
            for s, n in enumerate(lengths):
                if n == length:
                    codes[format(code, f"0{length}b")] = s
                    code += 1
            start = code >> 1

        def symbol():
            nonlocal pos
            end = pos + 1
            while text[pos:end] not in codes:
                end += 1
            s = codes[text[pos:end]]
            pos = end
            return s

        count = (self.logical + self.hunk - 1) // self.hunk
        types, last = [], 0
        while len(types) < count:
            s = symbol()
            if s == 7:
                types += [last] * (3 + symbol())
            elif s == 8:
                types += [last] * (19 + (symbol() << 4) + symbol())
            else:
                types.append(s)
                last = s
        self.map, own = [], 0
        for t in types[:count]:
            if t < 5:
                n = take(lbits) if t < 4 else self.hunk
                take(16)
                self.map.append((t, at, n))
                at += n
            elif t in (5, 9, 10):
                own = take(sbits) if t == 5 else own + (t == 10)
                self.map.append((5, own, 0))
            else:
                raise ValueError(f"hunk type {t}")

    def read_hunk(self, k):
        t, at, n = self.map[k]
        while t == 5:
            t, at, n = self.map[at]
        self.f.seek(at)
        data = self.f.read(n)
        if t == 4:
            return data
        frames = self.hunk // FRAME
        codec = self.codecs[t]
        if codec == b"cdfl":
            raise LookupError("FLAC")
        ecc = (frames + 7) // 8
        base = int.from_bytes(data[ecc : ecc + 2], "big")
        packed = data[ecc + 2 : ecc + 2 + base]
        if codec == b"cdzl":
            raw = zlib.decompressobj(-15).decompress(packed)
        else:
            filters = [{"id": lzma.FILTER_LZMA1, "lc": 3, "lp": 0, "pb": 2, "dict_size": 1 << 20}]
            raw = lzma.LZMADecompressor(lzma.FORMAT_RAW, filters=filters).decompress(packed, frames * 2352)
        return b"".join(raw[f * 2352 : f * 2352 + 2352] + bytes(96) for f in range(frames))

    def sector(self, lba):
        t = self.tracks[bisect.bisect_right([t[0] for t in self.tracks], lba) - 1]
        frame = t[2] + lba - t[0]
        k = frame * FRAME // self.hunk
        if self.cache[0] != k:
            self.cache = (k, self.read_hunk(k))
        at = frame * FRAME % self.hunk + 16
        return self.cache[1][at : at + 2048]


def main():
    p = argparse.ArgumentParser()
    p.add_argument("disc")
    p.add_argument("out")
    p.add_argument("--unpack")
    a = p.parse_args()
    disc = Chd(a.disc) if a.disc.lower().endswith(".chd") else Gdi(a.disc)
    base = next(t[0] for t in disc.tracks if t[0] >= 45000)
    volume = disc.sector(base + 16)
    assert volume[1:6] == b"CD001"
    extent, size = struct.unpack("<I", volume[158:162])[0], struct.unpack("<I", volume[166:170])[0]
    print("root at", extent, "size", size, "volume", volume[40:72], "sectors", struct.unpack("<I", volume[80:84])[0], file=sys.stderr)
    lines = []
    for s in range(size // 2048):
        d, at = disc.sector(extent + s), 0
        while at < 2048 and d[at]:
            name = d[at + 33 : at + 33 + d[at + 32]]
            if len(name) > 1:
                first, bytes_ = struct.unpack("<I", d[at + 2 : at + 6])[0], struct.unpack("<I", d[at + 10 : at + 14])[0]
                name = name.decode().split(";")[0]
                assert not d[at + 25] & 2, name
                sha, left, bad, out = hashlib.sha256(), bytes_, 0, None
                if a.unpack:
                    Path(a.unpack).mkdir(parents=True, exist_ok=True)
                    out = open(Path(a.unpack) / name, "wb")  # noqa: SIM115
                for k in range((bytes_ + 2047) // 2048):
                    try:
                        sector = disc.sector(first + k)[: min(left, 2048)]
                    except LookupError:
                        sector = b""
                        bad += 1
                        print(name, "sector", k, "FLAC", file=sys.stderr)
                    sha.update(sector)
                    if out:
                        out.write(sector)
                    left -= 2048
                if out:
                    out.close()
                lines.append(f"{name} {bytes_} {'-' if bad else sha.hexdigest()}\n")
            at += d[at]
    Path(a.out).write_text("".join(sorted(lines)))
    print(len(lines), "files", file=sys.stderr)


if __name__ == "__main__":
    main()
