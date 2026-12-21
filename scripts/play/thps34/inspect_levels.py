"""Per level: objects, models, vertices, faces, face flags, textures by size and depth, palettes, TRG node counts by type (plans THPS3+4.md L1).

    .tools/venv/bin/python scripts/play/thps34/inspect_levels.py DIR [BASE ...]

DIR: extract.py's output (or build/assets/all-pkr/files/data for THPS2's own, BASE like SKWARE). BASE defaults to every `*_t.trg` in DIR.
The world file is `<base>.psx`, else `<base>_g.psx` (THPS4). One block a level.
"""
from __future__ import annotations

import collections
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from tony.assets import PsxArchive, TrgArchive


def find(directory: Path, name: str) -> Path | None:
    for f in directory.iterdir():
        if f.name.lower() == name.lower():
            return f
    return None


def level(directory: Path, base: str) -> None:
    world = find(directory, base + ".psx") or find(directory, base + "_g.psx")
    print(f"== {base}: {world.name if world else 'no world file'}")
    if world:
        psx = PsxArchive.read(world)
        verts = sum(m.vertex_count for m in psx.models)
        faces = sum(m.face_count for m in psx.models)
        flags = collections.Counter(f for m in psx.models for f in m.face_flags)
        print(f"  world: {len(psx.objects)} objects, {len(psx.models)} models, {verts} vertices, {faces} faces, max {max(m.face_count for m in psx.models)} faces"
              f" / {max(m.vertex_count for m in psx.models)} vertices a model, {len(psx.texture_names)} texture names, tags {[t.tag_type for t in psx.tags]},"
              f" blockmap cells {[len(b.cells) for b in psx.blockmaps]}")
        print(f"  face flag words: {len(flags)} distinct, top {[(hex(k), n) for k, n in flags.most_common(8)]}")
    for suffix in ("_l.psx", "_o.psx", "_2.psx"):
        f = find(directory, base + suffix)
        if f is None:
            continue
        p = PsxArchive.read(f)
        sizes = collections.Counter((t.width, t.height, t.color_count) for t in p.textures)
        print(f"  {suffix}: {f.stat().st_size} bytes, {len(p.objects)} objects, {len(p.models)} models, {len(p.textures)} textures,"
              f" palettes {len(p.palettes4)}x4bit {len(p.palettes8)}x8bit, top sizes {sizes.most_common(5)}")
    trg = find(directory, base + "_t.trg")
    if trg:
        t = TrgArchive.read(trg)
        types = collections.Counter(n.node_type for n in t.nodes)
        print(f"  trg: version {t.version}, {len(t.nodes)} nodes, by type {dict(sorted(types.items()))}")


def main() -> int:
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    directory = Path(sys.argv[1])
    bases = sys.argv[2:] or sorted(f.name[:-6] for f in directory.iterdir() if f.name.lower().endswith("_t.trg"))
    for base in bases:
        try:
            level(directory, base)
        except ValueError as error:
            print(f"  read error: {error}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
