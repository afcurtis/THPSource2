"""The THPS3/THPS4 PSX disc's level files out of an image (plans THPS3+4.md L1).

    .tools/venv/bin/python scripts/play/thps34/extract.py IMAGE OUT [--all]

IMAGE: a raw `.bin` (2352-byte Mode 2 sectors, user data at +24) or an `.iso` (2048-byte sectors). A `.chd` goes through chdman first
(plans THPS3+4.md Standing facts: `chdman extractcd -i X.chd -o X.cue -ob X.bin`). Reads the ISO 9660 root for SYSTEM.CNF (the disc id),
CD.HED and CD.WAD; writes each named level file to OUT (`<base>.psx`, `_l`, `_o`, `_2`, `_g`, `_t.trg`, `.vab`) and OUT/names.txt (every
HED entry: hash, offset, size, name when known). --all also writes the unnamed entries as `hash_XXXXXXXX.bin`.
"""
from __future__ import annotations

import re
import struct
import sys
from pathlib import Path

THPS3 = ["aafoun", "aala", "aario", "aaburb", "aaair", "aaskil", "aacana", "aajap", "aadnhl"]
THPS4 = ["a1col", "a2sfp", "a3alc", "a5und", "a6shp", "a7kon", "a8lon", "a9xxx"]
SUFFIXES = [".psx", "_l.psx", "_o.psx", "_2.psx", "_g.psx", "_t.trg", "_t.psx"]
VABS3 = ["foun", "la", "rio", "sub", "ap", "skil", "can", "jap", "down"]
DISC_IDS = {"SLUS_014.19": "thps3", "SLUS_014.85": "thps4"}


def name_hash(name: str) -> int:
    r = 0xFFFFFFFF
    for b in name.lower().encode():
        m = r ^ b
        for _ in range(8):
            r = ((r << 1) | (r >> 31)) & 0xFFFFFFFF
            if m & 1:
                r ^= 0xEDB88320
            m >>= 1
    return r


class Image:
    def __init__(self, path: Path):
        self.data = path.read_bytes()
        if self.data[16 * 2352 + 24 + 1:16 * 2352 + 24 + 6] == b"CD001":
            self.raw = True
        elif self.data[16 * 2048 + 1:16 * 2048 + 6] == b"CD001":
            self.raw = False
        else:
            raise SystemExit(f"{path}: no ISO 9660 volume (not a PSX data track)")

    def sector(self, lba: int) -> bytes:
        if self.raw:
            at = lba * 2352 + 24
        else:
            at = lba * 2048
        return self.data[at:at + 2048]

    def read(self, lba: int, size: int) -> bytes:
        out = bytearray()
        while len(out) < size:
            out += self.sector(lba)
            lba += 1
        return bytes(out[:size])

    def root(self) -> dict[str, tuple[int, int]]:
        pvd = self.sector(16)
        rec = pvd[156:156 + 34]
        lba, size = struct.unpack_from("<I", rec, 2)[0], struct.unpack_from("<I", rec, 10)[0]
        data = self.read(lba, size)
        files, at = {}, 0
        while at < len(data):
            n = data[at]
            if n == 0:                      # records do not cross sectors
                at = (at // 2048 + 1) * 2048
                continue
            flba, fsize = struct.unpack_from("<I", data, at + 2)[0], struct.unpack_from("<I", data, at + 10)[0]
            name = data[at + 33:at + 33 + data[at + 32]].decode("ascii", "replace").split(";")[0]
            files[name.upper()] = (flba, fsize)
            at += n
        return files


def candidate_names(exe: bytes, game: str) -> set[str]:
    names = set()
    for base in THPS3 if game == "thps3" else THPS4:
        names.update(base + s for s in SUFFIXES)
    names.update(v + ".vab" for v in VABS3)
    for s in re.findall(rb"[A-Za-z0-9_\\/]{2,40}\.[A-Za-z0-9]{2,4}", exe):     # the exe's own file names
        names.add(s.decode().lower().replace("\\", "/").split("/")[-1])
    return names


def main() -> int:
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if len(args) != 2:
        print(__doc__)
        return 2
    image, out = Image(Path(args[0])), Path(args[1])
    root = image.root()
    game = next((g for k, g in DISC_IDS.items() if k in root), None)
    if game is None:
        ids = [k for k in root if k.startswith(("SLUS", "SLES", "SLPM", "SCUS"))]
        raise SystemExit(f"not a THPS3 or THPS4 USA PSX disc (ids {ids})")
    hed = image.read(*root["CD.HED"])
    wad_lba, wad_size = root["CD.WAD"]
    exe = image.read(*root[next(k for k in DISC_IDS if k in root)])
    names = {name_hash(n): n for n in candidate_names(exe, game)}
    out.mkdir(parents=True, exist_ok=True)
    lines, at, wrote = [], 0, 0
    while at + 12 <= len(hed):
        h, off, size = struct.unpack_from("<III", hed, at)
        if h == 0 and off == 0 and size == 0:
            break
        at += 12
        name = names.get(h)
        lines.append(f"{h:08x} {off:9d} {size:8d} {name or ''}")
        if off + size > wad_size:
            raise SystemExit(f"HED entry {h:08x} runs past CD.WAD")
        want = name is not None and (name.endswith((".psx", ".trg")) and name.startswith(tuple(THPS3 + THPS4)) or name.endswith(".vab"))
        if want or "--all" in sys.argv:
            # offsets are bytes into CD.WAD; CD.WAD is contiguous on the disc
            first, skip = wad_lba + off // 2048, off % 2048
            blob = image.read(first, skip + size)[skip:]
            (out / (name if want else f"hash_{h:08x}.bin")).write_bytes(blob)
            wrote += 1
    (out / "names.txt").write_text("\n".join(lines) + "\n")
    known = sum(1 for l in lines if len(l.split()) == 4)
    print(f"{game}: {len(lines)} entries, {known} named, {wrote} written to {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
