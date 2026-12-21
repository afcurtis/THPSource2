"""THPS4's goal icons and what each goal does in the level's script (plans THPS4career.md F1).

    .tools/venv/bin/python scripts/play/thps34/goals4.py DIR [BASE ...] [--table OVERLAY] [--all]

DIR: extract.py's output (`<base>_t.trg`). An icon is a type-5 node of kind 0x11, 0x15, 0x16 or 0x17; its last u16 is the goal's row. Its links are pulsed
at the goal's start and killed at its end: each linked node is printed with its script, two links deep. --table: the CD.WAD overlay with the goal tables, for
the rows' types and names. --all: also the other power-ups, every 0x42c0 / 0x4123 / 0x12c..0x12e in the file.
"""
from __future__ import annotations

import argparse
import collections
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from tony.assets import TrgArchive, _trg_decode_script

ICONS = (0x11, 0x15, 0x16, 0x17)
TABLES = {"a1col": 0x85B0, "a2sfp": 0x9080, "a3alc": 0x9904, "a5und": 0xA258, "a6shp": 0xAC18, "a7kon": 0xB490, "a8lon": 0xBD00, "a9xxx": 0xC1D0}
THPS4_OPCODES = {0x12C: 0, 0x12D: 1, 0x12E: 0}


class Level:
    def __init__(self, path: Path):
        self.data = path.read_bytes()
        self.nodes = TrgArchive.read(path).nodes

    def u16(self, offset: int) -> int:
        return struct.unpack_from("<H", self.data, offset)[0]

    def links(self, index: int) -> list[int]:
        n = self.nodes[index]
        at = {5: 4, 1: 6, 7: 6, 6: 2, 8: 2, 3: 2}.get(n.node_type)
        if at is None:
            return []
        return [self.u16(n.offset + at + 2 + 2 * k) for k in range(self.u16(n.offset + at))]

    def powerup(self, index: int) -> tuple[int, tuple[int, int, int], int]:
        n = self.nodes[index]
        position = (n.offset + self.u16(n.offset + 4) * 2 + 9) & ~3
        return self.data[n.offset + 2], struct.unpack_from("<3i", self.data, position), self.u16(position + 16)

    def script(self, index: int) -> str:
        n = self.nodes[index]
        out = _trg_decode_script(self.data, n)
        if out is None:
            return self.data[n.offset : n.offset + n.size].hex(" ", 2) if n.node_type in (1, 7) else ""
        words = []
        commands = list(out["commands"])
        for c in commands:
            if c["opcode"] in THPS4_OPCODES:
                # the THPS2 decoder stops here: read on after THPS4's command
                words.append(f"{c['opcode']:#x}{[self.u16(c['offset'] + 2)] if THPS4_OPCODES[c['opcode']] else ''}")
                raw = bytes.fromhex(c["raw"])[2 + 2 * THPS4_OPCODES[c["opcode"]] :]
                words.append(f"then {raw.hex(chr(32), 2)}")
            else:
                extra = c.get("string", c.get("arguments", c.get("argument", "")))
                words.append(f"{c['opcode']:#x}{extra if extra != '' else ''}")
        return " ".join(words)


def rows(table: Path, base: str) -> list[tuple[int, int, str]]:
    blob = table.read_bytes()
    out = []
    for r in range(28):
        kind, arg = struct.unpack_from("<ii", blob, TABLES[base] + r * 0x2C)
        name = struct.unpack_from("<I", blob, TABLES[base] + r * 0x2C + 0x14)[0]
        out.append((kind, arg, blob[name : blob.find(b"\0", name)].decode("latin-1")))
    return out


def show(level: Level, index: int, depth: int, seen: set[int]) -> None:
    n = level.nodes[index]
    pad = "      " + "  " * depth
    if index in seen:
        print(f"{pad}{index}: (above)")
        return
    seen.add(index)
    if n.node_type == 5:
        kind, position, last = level.powerup(index)
        print(f"{pad}{index} powerup {kind:#x} at {position} last {last}")
    else:
        subtype = f" kind {level.u16(n.offset + 2):#x}" if n.node_type in (1, 7) else ""
        print(f"{pad}{index} type {n.node_type}{subtype}: {level.script(index)}")
    if depth < 2:
        for link in level.links(index):
            show(level, link, depth + 1, seen)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("directory", type=Path)
    parser.add_argument("bases", nargs="*")
    parser.add_argument("--table", type=Path)
    parser.add_argument("--all", action="store_true")
    args = parser.parse_args()
    for base in args.bases or sorted(TABLES):
        level = Level(args.directory / f"{base}_t.trg")
        names = rows(args.table, base) if args.table else []
        print(f"== {base}")
        icons, others = [], collections.defaultdict(list)
        for n in level.nodes:
            if n.node_type == 5:
                kind, position, last = level.powerup(n.index)
                if kind in ICONS:
                    icons.append((last, kind, n.index, position))
                else:
                    others[kind].append(n.index)
        for goal, kind, index, position in sorted(icons):
            what = names[goal] if goal < len(names) else ""
            print(f"  goal {goal} icon {kind:#x} node {index} at {position} {what} links {level.links(index)}")
            seen: set[int] = {index}
            for link in level.links(index):
                show(level, link, 0, seen)
        print(f"  rows without an icon: {[r for r in range(28) if r not in {i[0] for i in icons}]}")
        if args.all:
            print("  power-ups:", {hex(k): v for k, v in sorted(others.items())})
            for n in level.nodes:
                body = level.data[n.offset : n.offset + n.size]
                hits = [(hex(op), struct.unpack_from("<H", body, at + 2)[0]) for at in range(0, len(body) - 3, 2)
                        for op in [struct.unpack_from("<H", body, at)[0]] if op in (0x42C0, 0x4123, 0x12C, 0x12D, 0x12E)]
                if hits and n.node_type in (1, 4, 6, 7, 15):
                    print(f"    node {n.index} type {n.node_type}: {hits}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
