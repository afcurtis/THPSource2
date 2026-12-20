"""The gaps each level has, from the retail gap checklist in a static image (stats.hpp kLevelGapTotals).

Usage: .tools/venv/bin/python scripts/play/retail/gap_totals.py [build/static/thawk2_static.img] [--cpp]
--cpp prints src/launcher/gap_names.hpp (each level's gap names, the launcher's level page lists them all).

The table at 0x00541990 has 0x2c-byte entries (+0 a word, 0 ends it; +4 the id, 0xfffe a header; +8 the name); a level's gaps are the entries whose
id % 10000 lies in the level record's range (0x0053c1f8 + level * 0x1ac, +0xb0 .. +0xb4). Counted by name, case ignored, as the launcher's gaps_found counts.
"""
import struct
import sys
from pathlib import Path

GAP_TABLE, GAP_STRIDE = 0x00541990, 0x2C
LEVEL_TABLE, LEVEL_STRIDE = 0x0053C1F8, 0x1AC


def load(path):
    data = Path(path).read_bytes()
    magic, _version, base, _ts, _size, count = struct.unpack_from("<4s5I", data, 0)
    assert magic == b"OTSD", "not a static image"
    at, parts = 24, []
    for _ in range(count):
        parts.append(struct.unpack_from("<2I", data, at))
        at += 8
    segments = []
    for va, length in parts:
        segments.append((va if va >= base else base + va, data[at:at + length]))
        at += length

    def read(address, size):
        for start, blob in segments:
            if start <= address < start + len(blob):
                return blob[address - start:address - start + size]
        raise KeyError(hex(address))

    return read


def main():
    args = [a for a in sys.argv[1:] if a != "--cpp"]
    read = load(args[0] if args else "build/static/thawk2_static.img")
    gaps, address = [], GAP_TABLE
    while True:
        entry = read(address, GAP_STRIDE)
        word, ident = struct.unpack_from("<IH", entry, 0)
        if word == 0:
            break
        if ident != 0xFFFE:
            gaps.append((ident % 10000, entry[8:].split(b"\0")[0].decode("latin1")))
        address += GAP_STRIDE
    totals, names = [], []
    for level in range(13):
        low, high = struct.unpack_from("<ii", read(LEVEL_TABLE + level * LEVEL_STRIDE + 0xB0, 8))
        first = {}
        for ident, name in gaps:
            if low <= ident <= high:
                first.setdefault(name.strip("[]").lower(), name)
        totals.append(len(first))
        names.append([first[k] for k in sorted(first)] if level < 10 else [])
        if "--cpp" not in sys.argv:
            print(level, low, high, totals[-1])
    if "--cpp" in sys.argv:
        print_cpp(names)
        return
    print("kLevelGapTotals (levels 10..12 share the Hangar's range: 0 there):", totals[:10] + [0, 0, 0])


def print_cpp(names):
    print("// Each THPS2 level's gaps by name, as the retail gap checklist has them (stats.hpp kLevelGapTotals counts the same, one a name, case ignored).")
    print("// Written by scripts/play/retail/gap_totals.py --cpp from a static image: rerun it rather than edit by hand. Levels 10..12: none (the Hangar's range).")
    print("#pragma once\n\nnamespace opentony::stats {\n")
    for level, items in enumerate(names[:10]):
        body = ", ".join('"' + n.replace("\\", "\\\\").replace('"', '\\"') + '"' for n in items)
        print(f"inline constexpr const char* kGapNames{level}[] = {{{body}}};")
    print("inline constexpr const char* const* kGapNames[10] = {" + ", ".join(f"kGapNames{i}" for i in range(10)) + "};")
    print("\n}  // namespace opentony::stats")


if __name__ == "__main__":
    main()
