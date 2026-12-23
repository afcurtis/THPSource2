"""The gaps each level has, from the retail gap checklist in a static image and THPS1's level files (gap_names.hpp kLevelGapTotals).

Usage: .tools/venv/bin/python scripts/play/retail/gap_totals.py [build/static/thawk2_static.img] [--cpp]
--cpp prints src/launcher/gap_names.hpp (each level's gap names, the launcher's level page lists them all; and the name of each gap bit of a career save).

THPS1 (launcher ids 14 + row): PARTYMOD's gap list (src/runtime/thps1_data.cpp kThps1Gaps) is grouped by kind, not level, and every THPS1 row's gap range
is the same, so a level's gaps are the ids its own TRG opens: a TRG command 0xc9 (complete_gap) with a non-zero checksum opens the gap of its id, and a
command point (type 6) whose key is that checksum and that runs a 0xc9 closes it (world_trig_commands.cpp). An id opened with no such closer cannot be
landed (Downhill Jam's 2609) and is left out, as are the 26 entries no level opens (the plain "[GAP]"s, "[]", ...). TRANSFER and KICKER GAP are opened
on several levels: each of them lists it. The TRGs are read from build/assets/all-pkr/files/data.

The table at 0x00541990 has 0x2c-byte entries (+0 a word, 0 ends it; +4 the id, 0xfffe a header; +8 the name); a level's gaps are the entries whose
id % 10000 lies in the level record's range (0x0053c1f8 + level * 0x1ac, +0xb0 .. +0xb4). Counted by name, case ignored, as the launcher's gaps_found counts.
"""
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tony.assets import TrgArchive, _trg_command_point_key, _trg_decode_script

THPS1_TRG = ["SKWARE", "SKSCHL", "SKMALL", "SKVANS", "SKDOWN", "SKJAM", "SKBURN", "SKSF", "SKROS"]   # THPS1 rows 0..8 (thps1_data.cpp)
THPS1_FIRST, BOARD_LEVELS = 14, 23   # scores.hpp kThps1First, kBoardLevelCount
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


def by_name(pairs):
    """One name per gap, case ignored (the first spelling), as the launcher's gaps_found counts; in name order, numbers by value ("25 FEET" before "100 FEET")."""
    first = {}
    for name in pairs:
        first.setdefault(name.strip("[]").lower(), name)
    return [first[k] for k in sorted(first, key=lambda k: [(0, int(p), "") if p.isdigit() else (1, 0, p) for p in re.split(r"(\d+)", k)])]


# Opened and closed by the TRG, yet never landable: Streets' KICKER GAP stands on a surface only the cut-down two-player level (SKSF_2.PSX) has, which THPSource2
# never loads (its Split Screen plays the full level)
NOT_LOADED = {("SKSF", 3320)}


def thps1_levels():
    """Each THPS1 row's gap names: the ids its TRG opens and closes (the module docstring)."""
    text = (ROOT / "src/runtime/thps1_data.cpp").read_text()
    body = text[text.index("kThps1Gaps["):text.index("kThps1GapCount")]
    names = {int(i): n for i, n in re.findall(r'\{0x\w+u, (\d+)u, \d+u, "([^"]*)"\}', body)}
    levels = []
    for trg_name in THPS1_TRG:
        path = ROOT / f"build/assets/all-pkr/files/data/{trg_name}_T.TRG"
        trg, data = TrgArchive.read(path), path.read_bytes()
        closers, opened = set(), {}
        for node in trg.nodes:
            script = _trg_decode_script(data, node)
            gaps = [c for c in (script or {}).get("commands", []) if c["opcode"] == 0xC9]
            if gaps and node.node_type == 6:
                links = struct.unpack_from("<H", data, node.offset + 2)[0]
                closers.add(struct.unpack_from("<I", data, _trg_command_point_key(node.offset, links))[0])
            for c in gaps:
                if c["checksum"]:
                    opened.setdefault(c["argument"], set()).add(c["checksum"])
        levels.append(by_name(names[i] for i, sums in opened.items() if sums & closers and names.get(i, "").strip("[]") and (trg_name, i) not in NOT_LOADED))
    return levels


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
    names, bits = [], []
    for level in range(13):
        low, high = struct.unpack_from("<ii", read(LEVEL_TABLE + level * LEVEL_STRIDE + 0xB0, 8))
        level_names = by_name(name for ident, name in gaps if low <= ident <= high)
        names.append(level_names if level < 10 else [])   # 10..12 share the Hangar's range: none
        if level < 10:   # a save's gap bit n: the nth entry of the table in the level's range (Career::gap_ordinal)
            place = {n.strip("[]").lower(): k for k, n in enumerate(level_names)}
            bits.append([place[name.strip("[]").lower()] for ident, name in gaps if low <= ident <= high])
        if "--cpp" not in sys.argv:
            print(level, low, high, len(level_names))
    names.append([])   # 13, a park
    names += thps1_levels()
    if "--cpp" in sys.argv:
        print_cpp(names, bits)
        return
    for level in range(THPS1_FIRST, BOARD_LEVELS):
        print(level, THPS1_TRG[level - THPS1_FIRST], len(names[level]))
    print("kLevelGapTotals:", [len(n) for n in names])


def print_cpp(names, bits):
    print("// Each level's gaps by name, one a name, case ignored, in name order: THPS2's 0..9 as the retail gap checklist has them, THPS1's 14..22 (14 + row) the")
    print("// gaps each level's TRG opens and closes. 10..12 (the Hangar's range; their visits count as THPS1's) and 13 (a park): none.")
    print("// Written by scripts/play/retail/gap_totals.py --cpp from a static image and the THPS1 TRGs: rerun it rather than edit by hand.")
    print("#pragma once\n\nnamespace opentony::stats {\n")
    for level, items in enumerate(names):
        if items:
            body = ", ".join('"' + n.replace("\\", "\\\\").replace('"', '\\"') + '"' for n in items)
            print(f"inline constexpr const char* kGapNames{level}[] = {{{body}}};")
    print(f"inline constexpr int kLevelGapTotals[{len(names)}] = {{" + ", ".join(str(len(n)) for n in names) + "};")
    print(f"inline constexpr const char* const* kGapNames[{len(names)}] = {{" + ", ".join(f"kGapNames{i}" if n else "nullptr" for i, n in enumerate(names)) + "};")
    print("// A career save's gap bits (career_saves.hpp): the place in kGapNames of the gap each bit of a level is, in the order of the game's gap table")
    for level, order in enumerate(bits):
        print(f"inline constexpr unsigned char kGapBits{level}[] = {{" + ", ".join(map(str, order)) + "};")
    print(f"inline constexpr int kGapBitCounts[{len(bits)}] = {{" + ", ".join(str(len(b)) for b in bits) + "};")
    print(f"inline constexpr const unsigned char* kGapBitNames[{len(bits)}] = {{" + ", ".join(f"kGapBits{i}" for i in range(len(bits))) + "};")
    print("\n}  // namespace opentony::stats")


if __name__ == "__main__":
    main()
