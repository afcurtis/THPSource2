"""The other fonts drawn from INGAME1's designs (plans fonts.md F5): writes the `draw` lines of core/font_hints/<FONT>.txt.

    family.py FONT...            rewrite the outlines block of each font's hints file (S2FONT2 S2FONT3 S2SKATA1 S2PARK1)
    family.py FONT --report      print each glyph's fit instead
    family.py FONT --only 39,59-65   rewrite only those glyphs' lines, in the file's own slant (a whole rewrite moves every glyph a little)

THPS2's fonts are one family of lettering at different sizes: each font is INGAME1's letters (outlines.py) put in its own frame. The frame
(the capitals' top and baseline, the width, the slant) is measured from the font's body, its bright core (colours of level `core` and up,
font_style::level); then each glyph's place and width are fitted to its own core (the most covered pixels, a design never bent). A glyph whose
design does not fit (another shape at the same index: S2FONT2's 45 is a heart, not INGAME1's box) stays the original (`skip`).
The C++ side leans each glyph by the font's slant about its baseline (`frame CAP PIVOT` in the hints) and draws it in the font's style.
"""
import math
import re
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import outlines
from glyph_keys import parse

ROOT = Path(__file__).resolve().parents[3]
FNT = ROOT / "build/assets/all-pkr/files/data"
HINTS = ROOT / "src/launcher/thpsource2/core/font_hints"

# per font: the body's level, a header for the hints file, how much rounder than INGAME1 its corners are, glyphs left original (the added
# 59..65 measured under 0.8 in the launcher: S2TRICKS's letters stand in a filled dark cell no rim copies; S2FONT3's up and down 0.78, 0.80)
FONTS = {
    "S2FONT2": {"core": 12, "round": 1.5, "skip": {45}, "about": "the workhorse: nearly every menu; bright letters in a dark glow"},
    "S2FONT3": {"core": 11, "round": 1.5, "skip": {45, 64, 65}, "about": "trick screens, level select, player select; a glow font"},
    "S2SKATA1": {"core": 12, "round": 1.5, "skip": {45}, "about": "the skater's name on the loading screen; a glow font"},
    "S2PARK1": {"core": 12, "round": 1.2, "skip": {45}, "about": "park editor piece names, 7 rows; light letters in a dark rim"},
    # F6: the shadowed and small fonts (rim style, the game draws the drop shadow)
    "MAINF": {"core": 13, "round": 1.5, "skip": {45}, "about": "menu items; chrome letters in a dark rim, drop shadow", "rim": True},
    "S2FONT1": {"core": 13, "round": 1.5, "skip": {45}, "about": "big titles and the loading screen; drop shadow", "rim": True},
    "S2TRICKS": {"core": 12, "round": 1.5, "skip": {45, *range(59, 66)}, "about": "trick names and HUD text in play; drop shadow", "rim": True},
    # F7: the HUD digits and the clock colon
    "TIME": {"core": 12, "round": 1.5, "skip": set(), "about": "HUD clock; redrawn digits", "rim": True},
    "SCORE": {"core": 10, "round": 1.5, "skip": set(), "about": "HUD score; redrawn digits", "rim": True},
    # S2MENU1 stays original: at 7 rows 21 of 59 fall back to exact and a line mixes both looks
    # S2BIO and S2GOAL stay original: another typeface (plain italic with lowercase), 43 of 57 capitals under 0.6
}

LETTERS = range(26)   # the frame is measured on the capitals


def level(psx):
    return ((psx & 31) * 2 + ((psx >> 5) & 31) * 3 + ((psx >> 10) & 31)) // 6


class Glyph:
    def __init__(self, index, pal, rec, core):
        stride, rows, third, width, pix = rec
        self.index, self.h, self.base = index, rows, third & 0xFF
        self.w = min(width, stride * 4)
        self.core = np.zeros((self.h, self.w), bool)
        self.opaque = np.zeros((self.h, self.w), bool)
        for y in range(self.h):
            for x in range(self.w):
                o = y * stride * 2 + x // 2
                v = (pix[o] >> (4 * (x & 1))) & 15 if o < len(pix) else 0
                self.opaque[y, x] = v != 0
                self.core[y, x] = v != 0 and level(pal[v]) >= core


def load(name, core):
    pal, recs = parse((FNT / f"{name}.FNT").read_bytes())
    return [Glyph(i, pal, r, core) for i, r in enumerate(recs)] + added_glyphs(name, core)


def added_glyphs(name, core):
    """The seven glyphs the game adds to a 59-glyph font (runtime/font_extension_glyphs.hpp, the same steps): outlines.ADDED sized to the 'A''s
    body, leaned, in the brightest colour with a rim of the darkest"""
    pal, recs = parse((FNT / f"{name}.FNT").read_bytes())
    if len(recs) != 59:
        return []
    lv = lambda c: (c & 31) + ((c >> 5) & 31) + ((c >> 10) & 31)
    ink = rim = 1
    bright, dark = -1, 1 << 20
    for k in range(1, 16):
        if pal[k] == 0:
            continue
        if lv(pal[k]) > bright:
            bright, ink = lv(pal[k]), k
        if lv(pal[k]) < dark:
            dark, rim = lv(pal[k]), k
    stride, rows, third, width, pix = recs[0]
    w = min(width, stride * 4)
    at = lambda x, y: (pix[y * stride * 2 + x // 2] >> (4 * (x & 1))) & 15
    top = bottom = first = last = -1
    lefts, rights = [], []
    for y in range(rows):
        ox = [x for x in range(w) if at(x, y)]
        bx = [x for x in ox if lv(pal[at(x, y)]) * 2 > bright + dark]
        if ox:
            first = y if first < 0 else first
            last = y
        if bx:
            top = y if top < 0 else top
            bottom = y
            lefts.append(bx[0] - ox[0])
            rights.append(ox[-1] - bx[-1])
    if top < 0:
        top = first = 1
        bottom = last = max(1, rows - 2)
        lefts = rights = [1]
    reach = lambda v: min(3, max(1, v))
    rim_t, rim_b = reach(top - first), reach(last - bottom)
    rim_l, rim_r = reach(sorted(lefts)[len(lefts) // 2]), reach(sorted(rights)[len(rights) // 2])
    body = max(3, bottom - top + 1)
    k = body / 10.0
    lean = outlines.ADDED_LEAN

    def inside(poly, x, y):
        n, inn = len(poly), False
        for i in range(n):
            (ax, ay), (bx, by) = poly[i], poly[i - 1]
            if (ay > y) != (by > y) and x < ax + (y - ay) / (by - ay) * (bx - ax):
                inn = not inn
        return inn

    out = []
    for index in range(59, 66):
        poly = outlines.ADDED[index]
        gw = rim_l + math.ceil((max(x for x, _y in poly) - 1 + lean * 10) * k) + rim_r
        gh = rim_t + body + rim_b
        cell = np.zeros((gh, gw), np.uint8)
        for y in range(gh):
            dy = 1 + (y + 0.5 - rim_t) / k
            for x in range(gw):
                if inside(poly, 1 + (x + 0.5 - rim_l) / k - lean * (11 - dy), dy):
                    cell[y, x] = ink
        if rim != ink:
            near = np.zeros_like(cell, bool)
            for y, x in zip(*np.nonzero(cell == ink)):
                near[max(0, y - rim_t):y + rim_b + 1, max(0, x - rim_l):x + rim_r + 1] = True
            cell[(cell == 0) & near] = rim
        g = Glyph.__new__(Glyph)
        g.index, g.h, g.w, g.base = index, gh, gw, (third & 0xFF) - bottom + rim_t + body - 1
        g.opaque = cell != 0
        g.core = g.opaque & np.vectorize(lambda v: v != 0 and level(pal[v]) >= core)(cell)
        out.append(g)
    return out


def frame_cap(glyphs):
    """The row the capitals stand on: the commonest base of the letters"""
    bases = [glyphs[i].base for i in LETTERS if i < len(glyphs) and glyphs[i].h > 0]
    if not bases:
        bases = [g.base for g in glyphs if g.h > 0]
    if not bases:
        return 0
    return max(set(bases), key=bases.count)


def core_lines(glyphs, cap):
    """The capitals' top line and baseline in the frame (a glyph standing on `cap`): the commonest first and last core row"""
    tops, bottoms = [], []
    for i in LETTERS:
        if i >= len(glyphs):
            continue
        g = glyphs[i]
        rows = np.nonzero(g.core.any(axis=1))[0]
        if len(rows) == 0:
            continue
        shift = cap - g.base
        tops.append(rows[0] + shift)
        bottoms.append(rows[-1] + 1 + shift)
    if not tops:
        tops = [int(np.nonzero(g.core.any(axis=1))[0][0]) for g in glyphs if g.h > 0 and np.nonzero(g.core.any(axis=1))[0].size]
    if not bottoms:
        bottoms = [int(np.nonzero(g.core.any(axis=1))[0][-1] + 1) for g in glyphs if g.h > 0 and np.nonzero(g.core.any(axis=1))[0].size]
    if not tops:
        return 1, glyphs[0].base
    return max(set(tops), key=tops.count), max(set(bottoms), key=bottoms.count)


def flatten(loops):
    """A drawn glyph's loops of (x, y, r) corners as polygons (the fillets as 8 segments a curve)"""
    polys = []
    for loop in loops:
        n = len(loop)
        pts = []
        for i, (x, y, r) in enumerate(loop):
            f = outlines.fillet(loop[i - 1][:2], (x, y), loop[(i + 1) % n][:2], r)
            if not f:
                pts.append((x, y))
                continue
            p0, c1, c2, p3 = f
            for k in range(9):
                t = k / 8
                a, b, c, d = (1 - t) ** 3, 3 * (1 - t) ** 2 * t, 3 * (1 - t) * t * t, t ** 3
                pts.append((a * p0[0] + b * c1[0] + c * c2[0] + d * p3[0], a * p0[1] + b * c1[1] + c * c2[1] + d * p3[1]))
        polys.append(np.array(pts))
    return polys


def coverage(polys, w, h, n=4):
    """The share of n x n samples of each pixel inside the polygons (even-odd)"""
    s = (np.arange(n) + 0.5) / n
    xs = (np.arange(w)[:, None] + s[None, :]).ravel()
    ys = (np.arange(h)[:, None] + s[None, :]).ravel()
    px, py = np.meshgrid(xs, ys)
    inside = np.zeros(px.shape, bool)
    for p in polys:
        q = np.roll(p, -1, axis=0)
        for (ax, ay), (bx, by) in zip(p, q):
            if ay == by:
                continue
            cross = (ay > py) != (by > py)
            xc = ax + (py - ay) / (by - ay) * (bx - ax)
            inside ^= cross & (xc > px)
    return inside.reshape(h, n, w, n).mean(axis=(1, 3))


class Frame:
    def __init__(self, cap, top, base, sx, slant, rnd):
        self.cap, self.top, self.base, self.sx, self.slant, self.round = cap, top, base, sx, slant, rnd

    def place(self, loops, dx, sxg):
        """INGAME1's design (top 1, baseline 11) into this frame, upright: x scaled by sxg about 0 and moved by dx"""
        sy = (self.base - self.top) / (outlines.B - outlines.T)
        k = self.round * (sxg + sy) / 2
        return [[(x * sxg + dx, self.top + (y - outlines.T) * sy, r * k) for x, y, r in loop] for loop in loops]

    def picture(self, loops, glyph):
        """Upright frame loops leaned and moved to the glyph's picture, as the launcher does (font_redraw::fit)"""
        down = glyph.base - self.cap
        return [[(x + self.slant * (y - self.base), y + down, r) for x, y, r in loop] for loop in loops]


def score(cov, glyph):
    """Intersection over union of the drawn body (coverage > 0.5) and the original's core, with the coverage's own softness"""
    inter = np.minimum(cov, glyph.core).sum()
    union = np.maximum(cov, glyph.core).sum()
    return inter / union if union else 0.0


def fit_glyph(frame, design, glyph, sx_range=(0.85, 1.15)):
    """The glyph's dx and width scale with the best score"""
    best = (-1.0, 0.0, frame.sx)
    xs = np.nonzero(glyph.core.any(axis=0))[0]
    if len(xs) == 0:
        return best
    for sxg in np.arange(sx_range[0], sx_range[1] + 1e-9, 0.05) * frame.sx:
        upright = frame.place(design, 0.0, sxg)
        allx = [x + frame.slant * (y - frame.base) for loop in upright for x, y, _r in loop]
        # start with the design's left edge on the core's
        dx0 = xs[0] - min(allx)
        for dx in np.arange(dx0 - 2.0, dx0 + 2.01, 0.25):
            loops = frame.picture(frame.place(design, dx, sxg), glyph)
            s = score(coverage(flatten(loops), glyph.w, glyph.h), glyph)
            if s > best[0]:
                best = (s, dx, sxg)
    return best


def measure_frame(name, glyphs, cfg):
    cap = frame_cap(glyphs)
    top, base = core_lines(glyphs, cap)
    designs = {i: make for i, _n, make in outlines.GLYPHS}
    samples = [i for i in (26, 27, 28, 29, 30, 31, 32, 33, 34, 35) if i < len(glyphs) and glyphs[i].h > 0]
    if not samples:
        samples = [i for i in LETTERS if i < len(glyphs) and glyphs[i].h > 0][:6]
    if not samples:
        samples = [i for i in range(len(glyphs)) if glyphs[i].h > 0][:6]
    # the width scale and slant: the pair that fits the capitals best
    best = None
    for slant in (-0.30, -0.25, -0.20, -0.15, -0.10, -0.05, 0.0):
        for sx in (0.5, 0.6, 0.7, 0.8, 0.9, 1.0, 1.1, 1.2, 1.3):
            f = Frame(cap, top, base, sx, slant, cfg["round"])
            total = sum(fit_glyph(f, designs[i](), glyphs[i], (1.0, 1.0))[0] for i in samples)
            if best is None or total > best[0]:
                best = (total, sx, slant)
    _t, sx, slant = best
    # refine
    for step in (0.05, 0.025):
        for _ in range(2):
            cands = [(sx + a * step, slant + b * step) for a in (-1, 0, 1) for b in (-1, 0, 1)]
            scored = []
            for csx, csl in cands:
                f = Frame(cap, top, base, csx, csl, cfg["round"])
                scored.append((sum(fit_glyph(f, designs[i](), glyphs[i], (1.0, 1.0))[0] for i in samples), csx, csl))
            _t, sx, slant = max(scored)
    return Frame(cap, top, base, sx, slant, cfg["round"])


def time_4():
    """TIME's own 4: open at the top, a left stem down to the bar, the right stem the full height (INGAME1's has a diagonal)"""
    l, r, s = -0.9, 11.4, outlines.STEM
    bar_t, bar_b = 6.2, 7.9
    return [outlines.poly((l, outlines.T), (l + s, outlines.T), (l + s, bar_t, 0.3), (r - s, bar_t, 0.3), (r - s, outlines.T), (r, outlines.T),
                          (r, outlines.B, 0.5), (r - s, outlines.B, 0.5), (r - s, bar_b, 0.3), (l, bar_b, 0.8))]


def time_9():
    """TIME's own 9: the bowl on top and the right stem straight down, no bottom bar (INGAME1's is the 6 turned)"""
    l, r, s = -0.9, 11.4, outlines.STEM
    bowl_b = 7.9
    outer = outlines.poly((l, outlines.T, outlines.RO), (r, outlines.T, outlines.RO), (r, outlines.B, 0.5), (r - s, outlines.B, 0.5),
                          (r - s, bowl_b, 0.3), (l, bowl_b, outlines.RM))
    return [outer, outlines.rect(l + s, 3.0, r - 3.6, 5.6, outlines.RI)]


def time_colon():
    """TIME's colon: two small dots 7 rows apart, the top one level with the digits' top bar"""
    return [outlines.rect(0.0, 3.3, 2.4, 4.9, 0.4), outlines.rect(0.0, 8.7, 2.4, 10.3, 0.4)]


# glyphs whose shape in TIME is not INGAME1's (the 4 open at the top, the 9 with no bottom bar, the colon's small far-apart dots)
TIME_OWN = {4: time_4, 9: time_9, 10: time_colon}
OWN = {"TIME": TIME_OWN}

# outlines already in a font's frame, written as they are (not fitted): MAINF's period with INGAME1's dot fitted to its core measured 0.79 against
# the original's opaque pixels (the drop shadow's corner) and fell back; rounder and 0.5 to the right it measures 0.825 (2026-12-20)
PLACED = {"MAINF": {39: lambda: [outlines.rect(0.0, 12.2, 4.0, 15.0, 1.2)]}}


def own(name, index):
    """A design of the font's own in place of INGAME1's (TIME's 4, 9 and colon; MAINF's period)"""
    return OWN.get(name, {}).get(index)


def rewrite_only(name, only):
    """Only the glyphs in `only` written again, fitted in the frame and slant the file already has"""
    cfg = FONTS[name]
    glyphs = load(name, cfg["core"])
    frame = measure_frame(name, glyphs, cfg)
    path = HINTS / f"{name}.txt"
    text = path.read_text(encoding="utf-8")
    frame.slant = float(re.search(r"^slant (\S+)", text, re.MULTILINE).group(1))
    designs = {i: (label, m) for i, label, m in outlines.GLYPHS}
    lines = text.split("\n")
    for index in sorted(only):
        if index >= len(glyphs) or glyphs[index].h == 0:
            continue
        label, make = designs[index]
        placed = PLACED.get(name, {}).get(index)
        if index in cfg["skip"]:
            line = f"glyph {index} {label}: exact"
        elif placed:
            line = f"glyph {index} {label}: draw {' '.join(outlines.path(loop) for loop in placed())}"
        else:
            make = own(name, index) or make
            s, dx, sxg = fit_glyph(frame, make(), glyphs[index])
            print(f"  {index:2} {label:12} iou {s:.3f} dx {dx:+.2f} width x{sxg:.3f}")
            line = f"glyph {index} {label}: " + (f"draw {' '.join(outlines.path(loop) for loop in frame.place(make(), dx, sxg))}" if s >= 0.6 else "exact")
        at = [i for i, x in enumerate(lines) if re.match(rf"glyph {index}[ :]", x)]
        if at:
            lines[at[0]] = line
        else:
            lines.insert(lines.index(outlines.END), line)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))


def build(name, report=False):
    cfg = FONTS[name]
    glyphs = load(name, cfg["core"])
    frame = measure_frame(name, glyphs, cfg)
    print(f"{name}: stands on {frame.cap}, top {frame.top}, baseline {frame.base}, width x{frame.sx:.3f}, slant {frame.slant:.3f}")
    lines = [outlines.BEGIN]
    weak = []
    if name in ("TIME", "SCORE"):
        digit_map = [(26, "0"), (27, "1"), (28, "2"), (29, "3"), (30, "4"),
                     (31, "5"), (32, "6"), (33, "7"), (34, "8"), (35, "9")]
        designed = set()
        for design_index, label in digit_map:
            glyph_index = design_index - 26
            if glyph_index >= len(glyphs):
                continue
            make = {i: m for i, _n, m in outlines.GLYPHS}[design_index]
            if name == "TIME":
                make = TIME_OWN.get(glyph_index, make)
            s, dx, sxg = fit_glyph(frame, make(), glyphs[glyph_index])
            if report:
                print(f"  {glyph_index:2} {label:12} iou {s:.3f} dx {dx:+.2f} width x{sxg:.3f}")
            upright = frame.place(make(), dx, sxg)
            lines.append(f"glyph {glyph_index} {label}: draw " + " ".join(outlines.path(loop) for loop in upright))
            designed.add(glyph_index)
        if len(glyphs) > 10:
            make = {i: m for i, _n, m in outlines.GLYPHS}[38]
            if name == "TIME":
                make = TIME_OWN[10]
            s, dx, sxg = fit_glyph(frame, make(), glyphs[10])
            if report:
                print(f"  10 colon       iou {s:.3f} dx {dx:+.2f} width x{sxg:.3f}")
            upright = frame.place(make(), dx, sxg)
            lines.append("glyph 10 colon: draw " + " ".join(outlines.path(loop) for loop in upright))
            designed.add(10)
        for glyph_index in range(len(glyphs)):
            if glyph_index not in designed and glyph_index not in weak:
                lines.append(f"glyph {glyph_index}: exact")
        lines.append(outlines.END)
        head = [f"# {name}, {cfg['about']} (plans fonts.md F7): INGAME1 digit designs (outlines.py) in this font's frame, written by family.py",
                f"core {cfg['core']}", "# rim, not a glow", f"frame {frame.cap} {frame.base}",
                f"slant {frame.slant:.3f}"]
        if weak:
            head.append(f"# left original (the design does not fit): {' '.join(map(str, weak))}")
        text = "\n".join(head) + "\n" + "\n".join(lines) + "\n"
        with open(HINTS / f"{name}.txt", "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print(f"{HINTS / (name + '.txt')}: 11 glyphs handled")
        return
    for index, label, make in outlines.GLYPHS:
        if index >= len(glyphs) or glyphs[index].h == 0:
            continue
        if index in cfg["skip"]:
            lines.append(f"glyph {index} {label}: exact")
            continue
        make = own(name, index) or make
        s, dx, sxg = fit_glyph(frame, make(), glyphs[index])
        if report or s < 0.6:
            print(f"  {index:2} {label:12} iou {s:.3f} dx {dx:+.2f} width x{sxg:.3f}")
        if s < 0.6:
            weak.append(index)
            lines.append(f"glyph {index} {label}: exact")
            continue
        upright = PLACED[name][index]() if index in PLACED.get(name, {}) else frame.place(make(), dx, sxg)
        lines.append(f"glyph {index} {label}: draw " + " ".join(outlines.path(loop) for loop in upright))
    designed = {index for index, _l, _m in outlines.GLYPHS}
    lines += [f"glyph {g.index}: exact" for g in glyphs if g.index not in designed and g.h > 0]   # no design: the original
    lines.append(outlines.END)
    head = [f"# {name}, {cfg['about']} (plans fonts.md F5): INGAME1's letters (outlines.py) in this font's frame, written by family.py",
            f"core {cfg['core']}", "# rim, not a glow" if name == "S2PARK1" or cfg.get("rim") else "glow", f"frame {frame.cap} {frame.base}",
            f"slant {frame.slant:.3f}"]
    if weak:
        head.append(f"# left original (the design does not fit): {' '.join(map(str, weak))}")
    text = "\n".join(head) + "\n" + "\n".join(lines) + "\n"
    if not report:
        out = HINTS / f"{name}.txt"
        with open(out, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print(f"{out}: {len(lines) - 2} glyphs drawn")


def parse_only(spec):
    out = set()
    for part in spec.split(","):
        a, _, b = part.partition("-")
        out.update(range(int(a), int(b or a) + 1))
    return out


def main():
    args = sys.argv[1:]
    only = None
    if "--only" in args:
        at = args.index("--only")
        only = parse_only(args[at + 1])
        del args[at:at + 2]
    names = [a for a in args if not a.startswith("--")] or list(FONTS)
    for name in names:
        if only is not None:
            rewrite_only(name, only)
        else:
            build(name, "--report" in args)


if __name__ == "__main__":
    main()
