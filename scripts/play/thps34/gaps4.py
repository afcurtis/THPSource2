"""Where a THPS4 level's gaps are, to ride them in career4.py (plans THPS4career.md F4).

    .tools/venv/bin/python scripts/play/thps34/gaps4.py K [ID ...] [--import DIR]

K: a row of the THPS4 set. For each gap id (all without one): its kind, points and name from gaps.bin, and for every trigger that opens it the node, the node that
closes it, and the trigger's place: the object of `<base>_g.psx` whose model has the node's checksum, its centre and its box in level units (y down).
--teleports: the level's 0x12c triggers in place of the gaps, with where they go; --areas: 0x12d; --resets: 0x98, back to a restart.
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from career4 import BASES
from goals4 import Level

from tony.assets import PsxArchive


def gap_rows(path: Path) -> dict[int, tuple[int, int, str]]:
    data = path.read_bytes()
    count = struct.unpack_from("<I", data, 4)[0]
    out = {}
    for k in range(count):
        kind, gap, points, name = struct.unpack_from("<IHhI", data, 8 + 12 * k)
        at = 8 + 12 * count + name
        out[gap] = (kind, points, data[at : data.index(b"\0", at)].decode("latin-1"))
    return out


def boxes(path: Path) -> dict[int, list[tuple[list[int], list[int]]]]:
    psx = PsxArchive.read(path)
    out: dict[int, list[tuple[list[int], list[int]]]] = {}
    for item in psx.objects:
        points = [(v.x, v.y, v.z) if hasattr(v, "x") else v[:3] for v in psx.models[item.model_index].vertices]
        if points:
            low = [min(p[i] for p in points) + (item.position[i] >> 12) for i in range(3)]
            high = [max(p[i] for p in points) + (item.position[i] >> 12) for i in range(3)]
            out.setdefault(psx.model_names[item.model_index], []).append((low, high))
    return out


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("row", type=int)
    parser.add_argument("ids", nargs="*", type=int)
    parser.add_argument("--import", dest="folder", type=Path, default=ROOT / "build/thps4-import")
    parser.add_argument("--teleports", action="store_true")
    parser.add_argument("--areas", action="store_true")
    parser.add_argument("--resets", action="store_true")
    args = parser.parse_args()
    folder = args.folder / "THPS4"
    level = Level(folder / f"{BASES[args.row]}_t.trg")
    places = boxes(folder / f"{BASES[args.row]}_g.psx")
    names = gap_rows(folder / "gaps.bin")

    def place(checksum: int) -> str:
        return "; ".join(f"centre {tuple((a + b) // 2 for a, b in zip(low, high, strict=True))} box {tuple(low)} .. {tuple(high)}" for low, high in places.get(checksum, [])) or "no object"

    commands = [n for n in level.nodes if n.node_type == 6]

    def checksum(node) -> int:
        return struct.unpack_from("<I", level.data, (node.offset + 4 + 2 * len(level.links(node.index)) + 3) & ~3)[0]

    wanted = 0x12C if args.teleports else 0x12D if args.areas else 0x98 if args.resets else 0
    found: dict[int, list[str]] = {}
    for node in commands:
        own = checksum(node)
        if wanted:
            if f"{wanted:#x}" in level.script(node.index).split("[")[0].split()[:1]:
                print(f"node {node.index} {own:08x} {place(own)} -> {[struct.unpack_from('<3i', level.data, level.nodes[k].offset + 4) for k in level.links(node.index)]}")
            continue
        for at in range(node.offset + 8, node.offset + node.size - 7, 2):
            if level.u16(at) == 0xC9:
                block = (at + 5) & ~3
                other, gap = struct.unpack_from("<IH", level.data, block)
                if gap in names:
                    closes = [n.index for n in commands if checksum(n) == other]
                    found.setdefault(gap, []).append(f"    node {node.index} {own:08x} closed by {closes or hex(other)}: {place(own)}")
                break
    for gap in sorted(args.ids or found):
        print(f"gap {gap} {names.get(gap)}")
        print("\n".join(found.get(gap, ["    opened by nothing"])))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
