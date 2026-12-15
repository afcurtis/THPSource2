"""Every glyph's texture key computed from a .FNT alone (vector fonts plan, F1).

    glyph_keys.py FNT_DIR                 the key of every glyph of the 15 fonts the PC game loads (font, glyph, size, key)
    glyph_keys.py FNT_DIR --check DUMP    how many of them a texture dump (OT_TEXTURE_DUMP: index.tsv) holds, per font
    glyph_keys.py FNT_DIR --census OUT    per run of a texture census (scripts/texture_census.py OUT): distinct glyphs drawn per font

The texture: the glyph's own width (record word 3) and rows, each padded up to a power of two with transparent texels; a palette entry 0 is
0x0000 (transparent), any other PlayStation colour 0bbbbbgggggrrrrr is 0x8000 | r << 10 | g << 5 | b (the STP bit dropped); format ARGB1555 (2).
"""
import struct
import sys
from pathlib import Path

PRIME = 0x100000001B3
FORMAT_ARGB1555 = 2  # OT_HAL_PIXEL_ARGB1555, src/hal/video.h


def fnv(width, height, fmt, rows):
    h = 0xCBF29CE484222325
    for word in (width, height, fmt):
        for shift in (0, 8, 16, 24):
            h = ((h ^ ((word >> shift) & 0xFF)) * PRIME) & 0xFFFFFFFFFFFFFFFF
    for b in rows:
        h = ((h ^ b) * PRIME) & 0xFFFFFFFFFFFFFFFF
    return h


def parse(data):
    count = struct.unpack_from("<I", data, 0)[0]
    recs = [struct.unpack_from("<4I", data, 4 + i * 16) for i in range(count)]
    pal_off = 4 + count * 16
    pal = struct.unpack_from("<16H", data, pal_off)
    cur = pal_off + 32
    glyphs = []
    for stride, rows, third, width in recs:
        units = (rows & 0xFF) * stride
        size = units * 2 + (2 if units & 1 else 0)
        glyphs.append((stride, rows & 0xFF, third, width & 0xFF, data[cur:cur + size]))
        cur += size
    return pal, glyphs


def pow2(n, least):
    p = least
    while p < n:
        p *= 2
    return p


def colour(psx):
    if psx == 0:
        return 0
    r, g, b = psx & 31, (psx >> 5) & 31, (psx >> 10) & 31
    return 0x8000 | (r << 10) | (g << 5) | b


def texture(pal, glyph):
    stride, rows, _third, width, pix = glyph
    pw = min(width, stride * 4)
    tw, th = pow2(pw, 1), pow2(rows, 1)
    out = bytearray(tw * th * 2)
    for y in range(rows):
        for x in range(pw):
            byte = pix[y * stride * 2 + x // 2]
            index = (byte >> 4) if x & 1 else (byte & 15)
            struct.pack_into("<H", out, (y * tw + x) * 2, colour(pal[index]))
    return tw, th, bytes(out)


USED = ("S2FONT2", "MAINF", "S2FONT1", "S2TRICKS", "S2MENU1", "INGAME1", "S2FONT3", "S2SKATA2", "LTISYMBOL", "S2BIO", "S2GOAL",
        "S2PARK1", "S2SKATA1", "TIME", "SCORE")


def fonts(fnt_dir):
    return [fnt_dir / f"{name}.FNT" for name in USED]


def glyph_keys(fnt_dir):
    """[(font, glyph index, width, height, key)]"""
    out = []
    for f in fonts(fnt_dir):
        pal, glyphs = parse(f.read_bytes())
        for index, glyph in enumerate(glyphs):
            tw, th, rows = texture(pal, glyph)
            out.append((f.stem, index, tw, th, f"{fnv(tw, th, FORMAT_ARGB1555, rows):016x}"))
    return out


def dump_keys(folder, drawn_only):
    keys = set()
    seen = folder / "seen.tsv"
    if drawn_only and seen.exists():
        for line in seen.read_text().splitlines():
            cols = line.split("\t")
            if len(cols) > 2 and cols[2] == "draw":
                keys.add(cols[1])
        return keys
    for line in (folder / "index.tsv").read_text().splitlines():
        if line and line[0] != "#":
            keys.add(line.split("\t")[0])
    return keys


def main():
    fnt_dir = Path(sys.argv[1])
    table = glyph_keys(fnt_dir)
    names = [f.stem for f in fonts(fnt_dir)]
    if len(sys.argv) == 2:
        for row in table:
            print("\t".join(map(str, row)))
        return
    if sys.argv[2] == "--check":
        keys = dump_keys(Path(sys.argv[3]), False)
        for name in names:
            mine = [row for row in table if row[0] == name]
            print(f"{name}\t{sum(row[4] in keys for row in mine)} of {len(mine)}")
        return
    runs = Path(sys.argv[3]) / "runs"
    print("run\t" + "\t".join(names))
    for folder in sorted(p for p in runs.iterdir() if p.is_dir()):
        keys = dump_keys(folder, True)
        counts = [len({row[1] for row in table if row[0] == name and row[4] in keys}) for name in names]
        print(folder.name + "\t" + "\t".join(str(c) for c in counts))


if __name__ == "__main__":
    main()
