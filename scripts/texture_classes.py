#!/usr/bin/env python3
"""The texture class table (texture-upscaling plan, T3): every known texture key gets a class, `world` (the 3D method) or `2d` (the HUD, fonts and menus method).

    python scripts/texture_classes.py CENSUS_DIR [--play LOG ...] [--table re/config/texture_classes.tsv] [--extend]
    python scripts/texture_classes.py --disc IMPORT/THPS1 TILED.tsv [--table ...]

--disc adds THPS1's Dreamcast textures from an import (no census run: the launcher puts them in the dump itself, core/upscale_setup.cpp add_disc_textures): every <key>.png of
levels, skaters and items, and the decks' boards (decks/g1*.bmp), class `world`, evidence `disc:wrap` or `disc:clamp` (repeated by some face of its files or not). TILED.tsv (key, 0 or 1)
is written by opentony_launcher_core_test with OPENTONY_PSX6="DISC_FILES|OUT". It replaces the table's `disc:` rows, so run it again when core/psx6_convert.cpp's output changes.

--extend keeps every row of the table as it is and adds only the keys it lacks, classified from CENSUS_DIR (a census of some runs only: THPS1's levels were
added so, 2026-12-13, from `--only '^thps1-'`). A player's upscaled set then keeps every texture it has (core/upscale.cpp: a new table that only adds rows
redoes only those keys).

CENSUS_DIR is the merged output of scripts/texture_census.py (index.tsv, seen.tsv, runs.tsv). A --play LOG is a run.txt of a played session with OT_TEXTURE_PACK_LOG=1
(`video: pack use: <key> <w>x<h> replaced|missed 2d|world` lines) or with OT_TEXTURE_DUMP (then give its folder: its index.tsv's use column counts as drawn evidence).
The rule, first match wins (`evidence` column):
  person         the row was set by hand in the table (kept when the table is written again)
  drawn          drawn in a census run or in play: `world` if it was ever drawn in the world, else `2d`; a key drawn both ways is `world` (evidence `drawn-both`, listed
                 for a look)
  rule:siblings  never drawn; the keys seen in exactly the same census runs (a font, a screen: it loads as a whole) include 3 or more drawn ones, all of one
                 class: that class (the menu font is in every menu's store and in the levels' too, for the pause menu: no rule below gets it right)
  rule:frontend  never drawn; in the store during a session run (menus, screens) and never in a level or skater run's store: `2d` (a session the recipe
                 marks `undrawn: world`, the park editor, counts as a level run here)
  rule:global    never drawn; in the store of every level (0-12) in one texture mode: fonts, HUD digits: `2d`
  rule:level     never drawn; in a level or skater run's store: `world`
The table holds keys and sizes only, never pictures: key, width, height, class, evidence, census (1: the recipe dumps it; 0: only play has seen it, a recipe gap).
Play's frames of the level select's movie (176 x 48, a key a frame) are not evidence: a movie stays original.
"""

from __future__ import annotations

import argparse
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_TABLE = ROOT / "re" / "config" / "texture_classes.tsv"
LEVELS = range(13)
SIBLINGS_DRAWN = 3   # rule:siblings needs this many drawn keys with the same run set, all of one class
HEADER = ("# The texture class table (docs/post_phase_5 texture-upscaling plan, T3), written by scripts/texture_classes.py from the census of\n"
          "# re/config/texture_census.yml and the person's play. Keys only (a hash of the texels, src/hal/texture_key.hpp), never pictures.\n"
          "# Edit a row's class by hand and set its evidence to `person`: the generator keeps it.\n"
          "# key\twidth\theight\tclass\tevidence\tcensus")
# The level select's Video box plays a movie into a 176 x 48 texture, a new key every frame (the person's play: 145 in one visit). A movie is not a texture
# set: play evidence of that size is dropped unless the census has the key (it has none), so its frames stay original and never become recipe gaps.
MOVIE_FRAME_SIZES = {(176, 48)}
PLAY_LINE = re.compile(r"video: pack use: ([0-9a-f]{16}) (\d+)x(\d+) (?:replaced|missed) (2d|world)")


def read_tsv(path: Path) -> list[list[str]]:
    return [line.split("\t") for line in path.read_text().splitlines() if line and not line.startswith("#")]


class Evidence:
    def __init__(self) -> None:
        self.size: dict[str, tuple[int, int]] = {}
        self.census: set[str] = set()
        self.world: set[str] = set()
        self.twod: set[str] = set()
        self.store_session: set[str] = set()     # in a session run (menus), drawn or walked
        self.store_level: set[str] = set()       # in a level or skater run
        self.per_level: dict[tuple[str, int], set[str]] = {}   # (texture mode, level) -> keys of that level's plain run
        self.runs: dict[str, set[str]] = {}       # key -> every census run that saw it (drawn or walked)

    def add_census(self, folder: Path) -> None:
        for cols in read_tsv(folder / "index.tsv"):
            key = cols[0]
            self.size[key] = (int(cols[1]), int(cols[2]))
            self.census.add(key)
            if cols[5] in ("world", "both"):
                self.world.add(key)
            if cols[5] in ("2d", "both"):
                self.twod.add(key)
        runs = {cols[0]: cols for cols in read_tsv(folder / "runs.tsv")}
        for tag, key, _how in read_tsv(folder / "seen.tsv"):
            run = runs.get(tag)
            if run is None:
                continue
            self.runs.setdefault(key, set()).add(tag)
            kind, mode, level = run[1], run[2], run[3]
            undrawn = run[11] if len(run) > 11 and run[11] else ("2d" if kind == "session" else "world")
            if undrawn == "2d":
                self.store_session.add(key)
            else:
                self.store_level.add(key)
                if kind == "level":
                    self.per_level.setdefault((mode, int(level)), set()).add(key)

    def add_play(self, path: Path) -> None:
        if path.is_dir():
            for cols in read_tsv(path / "index.tsv"):
                self._play(cols[0], int(cols[1]), int(cols[2]), cols[5])
            return
        for match in PLAY_LINE.finditer(path.read_text(errors="replace")):
            key, width, height, use = match.groups()
            self._play(key, int(width), int(height), use)

    def _play(self, key: str, width: int, height: int, use: str) -> None:
        if key not in self.census and (width, height) in MOVIE_FRAME_SIZES:
            return
        self.size.setdefault(key, (width, height))
        if use in ("world", "both"):
            self.world.add(key)
        if use in ("2d", "both"):
            self.twod.add(key)

    def global_keys(self) -> set[str]:
        """Keys in the store of every level, in one texture mode at least."""
        result: set[str] = set()
        for mode in {mode for mode, _ in self.per_level}:
            sets = [self.per_level.get((mode, level)) for level in LEVELS]
            if all(s is not None for s in sets):
                result |= set.intersection(*sets)
        return result


def sibling_classes(evidence: Evidence) -> dict[frozenset[str], str]:
    """run set -> the class every drawn key with exactly that run set has, when there are SIBLINGS_DRAWN of them or more and they agree (a font or a screen
    loads as a whole: its glyphs are in the same stores, and the ones a run drew say what the rest are)."""
    drawn: dict[frozenset[str], list[str]] = {}
    for key, runs in evidence.runs.items():
        if key in evidence.world or key in evidence.twod:   # drawn both ways counts as world, as in classify
            drawn.setdefault(frozenset(runs), []).append("world" if key in evidence.world else "2d")
    return {runs: uses[0] for runs, uses in drawn.items() if len(uses) >= SIBLINGS_DRAWN and len(set(uses)) == 1}


def classify(evidence: Evidence, person: dict[str, str]) -> dict[str, tuple[str, str]]:
    """key -> (class, evidence), by the rule in the module's docstring, in that order."""
    everywhere = evidence.global_keys()
    siblings = sibling_classes(evidence)
    table: dict[str, tuple[str, str]] = {}
    for key in evidence.size:
        if key in person:
            table[key] = (person[key], "person")
        elif key in evidence.world and key in evidence.twod:
            table[key] = ("world", "drawn-both")
        elif key in evidence.world:
            table[key] = ("world", "drawn")
        elif key in evidence.twod:
            table[key] = ("2d", "drawn")
        elif frozenset(evidence.runs.get(key, ())) in siblings:
            table[key] = (siblings[frozenset(evidence.runs[key])], "rule:siblings")
        elif key in evidence.store_session and key not in evidence.store_level:
            table[key] = ("2d", "rule:frontend")
        elif key in everywhere:
            table[key] = ("2d", "rule:global")
        elif key in evidence.store_level:
            table[key] = ("world", "rule:level")
        else:
            table[key] = ("world", "rule:none")   # seen nowhere a rule looks: cannot happen for a census key; a play key is always drawn
    return table


DISC_FOLDERS = ("levels", "skaters", "items")


def surface_key(width: int, height: int, rows: bytes) -> str:
    """src/hal/texture_key_hash.h, for an ARGB1555 surface (format 2)."""
    value = 0xCBF29CE484222325
    for byte in struct.pack("<3I", width, height, 2) + rows:
        value = (value ^ byte) * 0x100000001B3 & 0xFFFFFFFFFFFFFFFF
    return f"{value:016x}"


def board_key(bmp: bytes) -> tuple[str, int, int]:
    """The key of an 8-bit board (core/upscale_setup.cpp board_key), and its size."""
    offset, width, height = (struct.unpack_from("<i", bmp, at)[0] for at in (10, 18, 22))
    palette = 14 + struct.unpack_from("<I", bmp, 14)[0]
    stride, colours = (width + 3) & ~3, []
    for at in range(palette, offset - 3, 4):
        blue, green, red = (c >> 3 for c in bmp[at:at + 3])
        colours.append(0 if (red, green, blue) == (31, 0, 31) else 0x8000 | red << 10 | green << 5 | blue)
    rows = [bmp[offset + stride * y:][:width] for y in (range(height - 1, -1, -1) if height > 0 else range(-height))]
    return surface_key(width, abs(height), b"".join(struct.pack("<H", colours[index]) for row in rows for index in row)), width, abs(height)


def disc_rows(folder: Path, tiled: Path) -> dict[str, str]:
    """key -> its row, for the textures of an import of THPS1's Dreamcast disc."""
    repeats = {cols[0]: cols[1] == "1" for cols in read_tsv(tiled)}
    rows = {}
    for name in DISC_FOLDERS:
        for picture in (folder / name).glob("*.png"):
            width, height = struct.unpack(">2I", picture.read_bytes()[16:24])
            rows[picture.stem] = f"{picture.stem}\t{width}\t{height}\tworld\tdisc:{'wrap' if repeats[picture.stem] else 'clamp'}\t1"
    for board in sorted((folder / "decks").glob("g1*.bmp")):
        key, width, height = board_key(board.read_bytes())
        rows.setdefault(key, f"{key}\t{width}\t{height}\tworld\tdisc:clamp\t1")
    return rows


def extend_with_disc(table: Path, folder: Path, tiled: Path) -> int:
    kept = {cols[0]: "\t".join(cols) for cols in read_tsv(table) if not cols[4].startswith("disc:")}
    added = {key: row for key, row in disc_rows(folder, tiled).items() if key not in kept}
    rows = {**kept, **added}
    table.write_text("\n".join([HEADER, *(rows[key] for key in sorted(rows))]) + "\n")
    print(f"kept {len(kept)} rows; {len(added)} of the disc")
    return 0


def read_person(table: Path) -> dict[str, str]:
    if not table.exists():
        return {}
    return {cols[0]: cols[3] for cols in read_tsv(table) if len(cols) > 4 and cols[4] == "person"}


def write_table(path: Path, evidence: Evidence, table: dict[str, tuple[str, str]]) -> None:
    lines = [HEADER]
    for key in sorted(table):
        width, height = evidence.size[key]
        cls, why = table[key]
        lines.append(f"{key}\t{width}\t{height}\t{cls}\t{why}\t{int(key in evidence.census)}")
    path.write_text("\n".join(lines) + "\n")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("census", type=Path, nargs="?")
    parser.add_argument("--disc", type=Path, nargs=2, metavar=("IMPORT", "TILED"))
    parser.add_argument("--play", type=Path, action="append", default=[])
    parser.add_argument("--table", type=Path, default=DEFAULT_TABLE)
    parser.add_argument("--extend", action="store_true", help="keep the table's rows; add only the keys it lacks")
    args = parser.parse_args()
    if args.disc:
        return extend_with_disc(args.table, *args.disc)
    if args.census is None:
        parser.error("CENSUS_DIR or --disc")
    evidence = Evidence()
    evidence.add_census(args.census)
    for play in args.play:
        evidence.add_play(play)
    person = read_person(args.table)
    table = classify(evidence, person)
    if args.extend:
        kept = {cols[0]: "\t".join(cols) for cols in read_tsv(args.table)}
        added = {key: value for key, value in table.items() if key not in kept}
        lines = [HEADER] + [kept[key] if key in kept else f"{key}\t{evidence.size[key][0]}\t{evidence.size[key][1]}\t{added[key][0]}\t{added[key][1]}\t1"
                            for key in sorted({*kept, *added})]
        args.table.write_text("\n".join(lines) + "\n")
        table = added
        print(f"kept {len(kept)} rows; added:", end=" ")
    else:
        write_table(args.table, evidence, table)
    counts: dict[tuple[str, str], int] = {}
    for cls, why in table.values():
        counts[(cls, why)] = counts.get((cls, why), 0) + 1
    print(f"{len(table)} keys -> {args.table}; not in the census: {sum(1 for k in table if k not in evidence.census)}")
    for (cls, why), n in sorted(counts.items()):
        print(f"  {cls:5} {why:14} {n}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
