"""INGAME1's letters drawn as outlines (plans fonts.md F4c): writes the `draw` lines of src/launcher/thpsource2/core/font_hints/INGAME1.txt.

    outlines.py            rewrite the block between the BEGIN/END outlines lines of the hints file
    outlines.py --print    print it instead

Each glyph is drawn upright in a capital's frame (font_redraw.hpp: body rows 1..10, top line y 1, baseline y 11, x the picture column at the
baseline); the launcher leans it by the font's slant and moves it to the glyph's rows. A shape is a polygon whose corners carry a radius (a
fillet, a cubic close to a circular arc), outer outlines and holes filled even-odd: loops of one glyph must not cross.

The rules, so every letter matches (measured from the original, plans fonts.md F4c):
  stems 4 wide, bars 2 high (rows 1-3, 5-7, 9-11), bowls' outer corners RO, counters' corners RI, square corners SQ.
"""
import math
import re
import sys
from pathlib import Path

HINTS = Path(__file__).resolve().parents[3] / "src/launcher/thpsource2/core/font_hints/INGAME1.txt"
BEGIN = "# BEGIN outlines: written by scripts/play/fonts/outlines.py, do not edit"
END = "# END outlines"

T, B = 1.0, 11.0          # top line, baseline
STEM = 4.0                # an upright stroke's width
SQ = 0.35                 # a square corner's radius
RO = 3.2                  # a bowl's outer corner (O, C, G, D, U, 6, 9)
RM = 2.0                  # a softer outer corner (B, P, R, 3, 5, S, J)
RI = 1.2                  # a counter's corner
BAND = 4.8                # a shallow diagonal's width along a row (Z, 2): about 2.3 across
TENSION = 1.08            # the fillets a little fuller than a circle: the font's squarish bowls


def fillet(prev, v, nxt, r):
    """The corner at v rounded with radius r: (start, control 1, control 2, end), or None when it stays sharp"""
    ax, ay = prev[0] - v[0], prev[1] - v[1]
    bx, by = nxt[0] - v[0], nxt[1] - v[1]
    la, lb = math.hypot(ax, ay), math.hypot(bx, by)
    if r <= 0 or la < 1e-9 or lb < 1e-9:
        return None
    ax, ay, bx, by = ax / la, ay / la, bx / lb, by / lb
    inner = math.acos(max(-1.0, min(1.0, ax * bx + ay * by)))   # the angle between the two edges at v
    turn = math.pi - inner
    if turn < 1e-3:
        return None
    t = min(r * math.tan(turn / 2), 0.5 * la, 0.5 * lb)
    k = TENSION * 4 / 3 * math.tan(turn / 4) / math.tan(turn / 2)
    p1 = (v[0] + ax * t, v[1] + ay * t)
    p2 = (v[0] + bx * t, v[1] + by * t)
    c1 = (p1[0] + (v[0] - p1[0]) * k, p1[1] + (v[1] - p1[1]) * k)
    c2 = (p2[0] + (v[0] - p2[0]) * k, p2[1] + (v[1] - p2[1]) * k)
    return p1, c1, c2, p2


def poly(*verts):
    """A closed outline through (x, y) or (x, y, radius) corners; radius SQ when not given"""
    vs = [(v[0], v[1], v[2] if len(v) > 2 else SQ) for v in verts]
    return vs


def rect(x0, y0, x1, y1, r=SQ):
    return poly((x0, y0, r), (x1, y0, r), (x1, y1, r), (x0, y1, r))


def path(loop):
    """M/L/C/Z text of one outline"""
    n = len(loop)
    corners = []
    for i, (x, y, r) in enumerate(loop):
        f = fillet(loop[i - 1][:2], (x, y), loop[(i + 1) % n][:2], r)
        corners.append(f if f else ((x, y),) * 4)

    def pt(p):
        return f"{p[0]:.3f} {p[1]:.3f}".replace(".000", "")

    out = [f"M {pt(corners[0][3])}"]
    for i in list(range(1, n)) + [0]:
        start, c1, c2, end = corners[i]
        out.append(f"L {pt(start)}")
        if start != end:
            out.append(f"C {pt(c1)} {pt(c2)} {pt(end)}")
    out.append("Z")
    return " ".join(out)


def x_at(p, q, y):
    """x where the line through p and q crosses y"""
    return p[0] + (q[0] - p[0]) * (y - p[1]) / (q[1] - p[1])


def meet(p1, p2, q1, q2):
    """Where the line p1-p2 meets the line q1-q2"""
    d1 = (p2[0] - p1[0], p2[1] - p1[1])
    d2 = (q2[0] - q1[0], q2[1] - q1[1])
    den = d1[0] * d2[1] - d1[1] * d2[0]
    t = ((q1[0] - p1[0]) * d2[1] - (q1[1] - p1[1]) * d2[0]) / den
    return (p1[0] + d1[0] * t, p1[1] + d1[1] * t)


def rot180(loops, cx, cy=6.0):
    """The glyph turned half round about (cx, cy): a 6 becomes a 9"""
    return [[(2 * cx - x, 2 * cy - y, r) for x, y, r in loop] for loop in loops]


def moved(loops, dx=0.0, dy=0.0):
    return [[(x + dx, y + dy, r) for x, y, r in loop] for loop in loops]


# ---- the letters --------------------------------------------------------------------------------------------------------------------------

def bowl_o(x0, x1):
    """O and 0: a rounded box, its counter a smaller one"""
    return [rect(x0, T, x1, B, RO), rect(x0 + STEM, 3, x1 - STEM, 9, RI)]


def glyph_A():
    # "/" left leg, flat top, the right leg near upright (the font's Λ, as in M); crossbar rows 6-8
    lo_b, lo_t = (-0.2, B), (4.5, T)                 # left leg, outside
    ro_t, ro_b = (10.4, T), (13.2, B)                # right leg, outside
    li_b, li_t = (lo_b[0] + STEM, B), (lo_t[0] + STEM, T)
    ri_b, ri_t = (ro_b[0] - 3.8, B), (ro_t[0] - 3.8, T)
    bar_lo, bar_hi = 8.0, 6.0
    outer = poly(lo_b, (lo_t[0], T, 0.6), (ro_t[0], T, 1.6), ro_b, ri_b,
                 (x_at(ri_b, ri_t, bar_lo), bar_lo), (x_at(li_b, li_t, bar_lo), bar_lo), li_b)
    apex = meet(li_b, li_t, ri_b, ri_t)
    hole = poly((x_at(li_b, li_t, bar_hi), bar_hi, 0.25), (apex[0], apex[1], 0.3), (x_at(ri_b, ri_t, bar_hi), bar_hi, 0.25))
    return [outer, hole]


def glyph_B():
    l, rt, rb = 0.2, 11.4, 12.0
    outer = poly((l, T), (rt, T, 1.4), (rt, 5.5, 0.9), (rt - 0.6, 6.0, 0.25), (rb, 6.5, 0.9), (rb, B, RM), (l, B))
    return [outer, rect(l + STEM, 3, rt - 3.5, 5, 0.7), rect(l + STEM, 7, rb - 3.6, 9, 0.7)]


def c_shape(left, top_end, bottom_end):
    return [(top_end, T), (left, T, RO), (left, B, RO), (bottom_end, B), (bottom_end, 9), (left + STEM, 9, RI), (left + STEM, 3, RI),
            (top_end, 3)]


def glyph_C():
    return [poly(*c_shape(-0.9, 11.3, 10.8))]


def glyph_D():
    l, r = 0.3, 12.8
    return [poly((l, T), (r, T, RO), (r, B, RO), (l, B)), poly((l + STEM, 3, 0.3), (r - STEM, 3, RI + 0.3), (r - STEM, 9, RI + 0.3), (l + STEM, 9, 0.3))]


def e_shape(l, top, mid, bottom, left_r=RM):
    s = l + STEM
    return [(l, T, left_r), (top, T), (top, 3), (s, 3, 0.4), (s, 5, 0.4), (mid, 5), (mid, 7), (s, 7, 0.4), (s, 9, 0.4), (bottom, 9),
            (bottom, B), (l, B, left_r)]


def glyph_E():
    return [poly(*e_shape(0.3, 12.2, 11.6, 12.0))]


def glyph_F():
    l = 0.1
    s = l + STEM
    return [poly((l, T, RM), (12.2, T), (12.2, 3), (s, 3, 0.4), (s, 5, 0.4), (11.6, 5), (11.6, 7), (s, 7, 0.4), (s, B), (l, B))]


def glyph_G():
    l = -0.9
    return [poly((11.3, T), (l, T, RO), (l, B, RO), (11.6, B, 2.6), (11.6, 5), (6.2, 5), (6.2, 7), (11.6 - STEM, 7, 0.4),
                 (11.6 - STEM, 9, RI), (l + STEM, 9, RI), (l + STEM, 3, RI), (11.3, 3))]


def glyph_H():
    l, r = 0.3, 12.4
    return [poly((l, T), (l + STEM, T), (l + STEM, 5, 0.4), (r - STEM, 5, 0.4), (r - STEM, T), (r, T), (r, B), (r - STEM, B),
                 (r - STEM, 7, 0.4), (l + STEM, 7, 0.4), (l + STEM, B), (l, B))]


def glyph_I():
    return [rect(0.3, T, 0.3 + STEM, B)]


def glyph_J():
    r = 12.4
    return [poly((r - STEM, T), (r, T), (r, B, RO), (0.7, B), (0.7, 9), (r - STEM, 9, RI))]


def glyph_K():
    l = 0.3
    s = l + STEM
    arm_top_l, arm_top_r = (8.4, T), (12.4, T)
    leg_foot_l, leg_foot_r = (8.0, B), (12.0, B)
    arm_root = (s, 4.3)                                # the arm's upper side meets the stem
    leg_root = (s, 8.0)                                # the leg's lower side meets the stem
    arm_dir = (arm_top_l[0] - arm_root[0], arm_top_l[1] - arm_root[1])
    leg_dir = (leg_foot_l[0] - leg_root[0], leg_foot_l[1] - leg_root[1])
    crotch = meet(arm_top_r, (arm_top_r[0] - arm_dir[0], arm_top_r[1] - arm_dir[1]),
                  leg_foot_r, (leg_foot_r[0] - leg_dir[0], leg_foot_r[1] - leg_dir[1]))
    return [poly((l, T), (s, T), (arm_root[0], arm_root[1], 0.5), arm_top_l, arm_top_r, (crotch[0], crotch[1], 0.6), leg_foot_r,
                 leg_foot_l, (leg_root[0], leg_root[1], 0.5), (s, B), (l, B))]


def glyph_L():
    l = -0.7
    return [poly((l, T), (l + STEM, T), (l + STEM, 9, 0.4), (10.8, 9), (10.8, B), (l, B, RM))]


def glyph_M():
    # /‾|/‾| : the left leg, a top, the middle stem, a "/" up to the second top, the right stem
    n1, n2 = (7.6, 3.0), (17.6, 3.0)                    # the two counters' tops (open at the baseline)
    leg_in = lambda y: n1[0] - 0.46 * (y - n1[1])
    slash_r = lambda y: n2[0] - 0.5 * (y - n2[1])
    mid_r, right_r = 11.2, 21.4
    slash_l = lambda y: slash_r(y) - STEM
    notch_y = T + (slash_l(T) - mid_r) / 0.5
    return [poly((leg_in(B) - STEM, B), (leg_in(T) - STEM, T, 0.5), (mid_r, T), (mid_r, notch_y, 0.4), (slash_l(T), T), (right_r, T),
                 (right_r, B), (n2[0], B), (n2[0], n2[1], 0.3), (slash_r(B), B), (n1[0], B), (n1[0], n1[1], 0.3), (leg_in(B), B))]


def glyph_N():
    l, r = 0.4, 14.4
    s = l + STEM
    dl = lambda y: s + 0.45 * (y - 3)
    dr = lambda y: dl(y) + 4.2
    rs = r - 3.8
    notch_y = 3 + (rs - dr(3)) / 0.45
    return [poly((l, B), (l, T, RM), (dr(T), T), (rs, notch_y, 0.4), (rs, T), (r, T), (r, B, 2.6), (dl(B), B), (s, 3, 0.4), (s, B))]


def glyph_O():
    return bowl_o(-1.0, 14.0)


def p_bowl(l, r, bottom=7):
    return [(l, T), (r, T, 1.4), (r, bottom, RM)]


def glyph_P():
    l, r = 0.3, 11.6
    return [poly(*p_bowl(l, r), (l + STEM, 7, 0.4), (l + STEM, B), (l, B)), rect(l + STEM, 3, r - 3.6, 5, 0.7)]


def glyph_Q():
    l, r = -1.0, 14.0
    outer = poly((l, T, RO), (r, T, RO), (r, B, 0.5), (l, B, RO))
    # the tail: a band from the bottom right corner up into the counter
    cl, cr = l + STEM, r - STEM
    up = lambda x: 7.0 + 0.62 * (x - cr)
    tip_top = (6.3, up(6.3))
    tip_bottom = (5.5, tip_top[1] + 1.5)
    low_x9 = tip_bottom[0] + (9 - tip_bottom[1]) / 0.62
    counter = poly((cl, 3, RI), (cr, 3, RI), (cr, 7.0, 0.3), (tip_top[0], tip_top[1], 0.5), (tip_bottom[0], tip_bottom[1], 0.5),
                   (low_x9, 9, 0.3), (cl, 9, RI))
    return [outer, counter]


def glyph_R():
    l, r = 0.3, 11.6
    s = l + STEM
    return [poly(*p_bowl(l, r), (s + 4.0, 7, 0.3), (12.2, B), (8.2, B), (s, 7, 0.3), (s, B), (l, B)), rect(s, 3, r - 3.6, 5, 0.7)]


def s_shape(l, r, top=T, bottom=B, inset=STEM, r_out=2.4):
    """S and $: rows top..bottom split into three bars and two gaps"""
    h = (bottom - top) / 5
    y1, y2, y3, y4 = top + h, top + 2 * h, top + 3 * h, top + 4 * h
    return [(r - 0.1, top), (r - 0.1, y1), (l + inset, y1, 0.8), (l + inset, y2, 0.8), (r, y2, 1.8), (r, bottom, r_out), (l, bottom),
            (l, y4), (r - inset, y4, 0.8), (r - inset, y3, 0.8), (l, y3, 1.8), (l, top, r_out)]


def glyph_S():
    return [poly(*s_shape(-0.3, 11.4))]


def glyph_T():
    return [poly((-0.8, T), (9.0, T), (9.0, 3), (6.0, 3, 0.4), (6.0, B), (2.0, B), (2.0, 3, 0.4), (-0.8, 3))]


def glyph_U():
    l, r = -0.6, 11.6
    return [poly((l, T), (l + STEM, T), (l + STEM, 9, RI + 0.3), (r - STEM, 9, RI + 0.3), (r - STEM, T), (r, T), (r, B, RO + 0.3), (l, B, RO + 0.3))]


def glyph_V():
    lo_t, lo_b = (-1.8, T), (1.9, B)
    ro_t, ro_b = (12.2, T), (7.9, B)
    li_t, ri_t = (lo_t[0] + 4.2, T), (ro_t[0] - 4.2, T)
    li_b, ri_b = (lo_b[0] + 4.2, B), (ro_b[0] - 4.2, B)
    crotch = meet(li_t, li_b, ri_t, ri_b)
    return [poly(lo_t, li_t, (crotch[0], crotch[1], 0.5), ri_t, ro_t, (ro_b[0], B, 0.6), (lo_b[0], B, 0.6))]


def glyph_W():
    return rot180(glyph_M(), (-0.1 + 21.4) / 2)


def glyph_X():
    a_t, a_b = 0.2, 9.6                                   # the "\" band's left side at the top and the baseline
    b_t, b_b = 9.4, 0.0                                   # the "/" band's left side
    w = 4.6
    L1 = ((a_t, T), (a_b, B))
    R1 = ((a_t + w, T), (a_b + w, B))
    L2 = ((b_t, T), (b_b, B))
    R2 = ((b_t + w, T), (b_b + w, B))
    top, bottom = meet(*R1, *L2), meet(*L1, *R2)
    left, right = meet(*L1, *L2), meet(*R1, *R2)
    return [poly((a_t, T), (a_t + w, T), (top[0], top[1], 0.4), (b_t, T), (b_t + w, T), (right[0], right[1], 0.5), (a_b + w, B), (a_b, B),
                 (bottom[0], bottom[1], 0.4), (b_b + w, B), (b_b, B), (left[0], left[1], 0.5))]


def glyph_Y():
    c, half, arm = 4.8, 1.9, 4.8
    sl, sr = c - half, c + half
    lt, rt = (c - 6.4, T), (c + 6.4, T)
    slope = (sl - lt[0]) / 5.6                            # the arms reach the stem 5.6 rows down
    join = T + (sl - lt[0]) / slope
    crotch_y = T + (c - (lt[0] + arm)) / slope
    return [poly(lt, (lt[0] + arm, T), (c, crotch_y, 0.5), (rt[0] - arm, T), rt, (sr, join, 1.2), (sr, B), (sl, B), (sl, join, 1.2))]


def glyph_Z():
    lo = lambda y: 13.0 - 1.826 * (y - 3.8)
    up = lambda y: lo(y) - BAND
    up_y = 3.8 + (13.0 - BAND - 0.6) / 1.826
    return [poly((0.6, T), (13.0, T), (13.0, 3.8, 0.8), (lo(9), 9, 0.6), (12.6, 9), (12.6, B), (0.6, B), (0.6, up_y, 0.8), (up(3), 3, 0.6),
                 (0.6, 3))]


def glyph_0():
    return bowl_o(-1.0, 14.0)


def glyph_1():
    return [poly((-1.8, T, 0.5), (2.4, T, 0.5), (4.4, 3.2, 0.5), (4.4, B), (0.6, B), (0.6, 4.2, 0.6))]


def glyph_2():
    lo = lambda y: 13.4 - 1.826 * (y - 3.6)
    up = lambda y: lo(y) - BAND
    up_y = 3.6 + (13.4 - BAND - (-0.2)) / 1.826
    return [poly((2.6, 4.0), (2.6, T, 1.5), (13.4, T, 2.6), (13.4, 3.6, 1.5), (lo(9), 9, 0.6), (12.6, 9), (12.6, B), (-0.2, B),
                 (-0.2, up_y, 0.8), (up(3), 3, 0.6), (4.6, 3, 0.3), (4.6, 4.0))]


def glyph_3():
    r = 12.4
    s = r - STEM
    return [poly((0.4, T), (r, T, RM), (r, B, 2.6), (0.6, B), (0.6, 9), (s, 9, 0.8), (s, 7, 0.5), (5.0, 7), (5.0, 5), (s, 5, 0.5), (s, 3, 0.8),
                 (0.4, 3))]


def glyph_4():
    st_l, st_r = 7.0, 10.8
    o_t, o_b = (4.2, T), (-1.0, 7.0)                      # the diagonal's outer side
    i_x = lambda y: x_at(o_t, o_b, y) + 3.6
    outer = poly(o_b, (o_t[0], T, 0.8), (st_r, T, 0.5), (st_r, B), (st_l, B), (st_l, 9, 0.3), (-1.0, 9))
    counter = poly((i_x(3.0), 3.0, 0.3), (st_l, 3.0, 0.4), (st_l, 7.0, 0.4), (i_x(7.0), 7.0, 0.3))
    return [outer, counter]


def glyph_5():
    l, r = -0.4, 11.4
    return [poly((l, T), (r, T), (r, 3), (l + STEM, 3, 0.4), (l + STEM, 5, 0.4), (r, 5, RM), (r, B, 2.6), (-0.3, B), (-0.3, 9),
                 (r - STEM, 9, 0.8), (r - STEM, 7, 0.8), (l, 7))]


def glyph_6():
    l, r = -0.9, 11.4
    return [poly((11.3, T), (11.3, 3), (l + STEM, 3, RI), (l + STEM, 5, 0.4), (r, 5, 1.6), (r, B, 2.6), (l, B, RO), (l, T, RO)),
            rect(l + STEM, 7, r - 3.8, 9, 0.8)]


def glyph_7():
    return [poly((-1.8, T), (10.0, T, RM), (10.0, B), (6.4, B), (6.4, 3, 0.5), (-1.8, 3))]


def glyph_8():
    lt, rt, lb, rb = -0.2, 11.2, -0.6, 11.6
    outer = poly((lt, T, RM), (rt, T, RM), (rt, 5.5, 0.9), (rt - 0.5, 6.0, 0.25), (rb, 6.5, 0.9), (rb, B, RM), (lb, B, RM),
                 (lb, 6.5, 0.9), (lb + 0.7, 6.0, 0.25), (lt, 5.5, 0.9))
    return [outer, rect(lt + 3.8, 3, rt - 3.6, 5, 0.7), rect(lb + 3.8, 7, rb - 3.8, 9, 0.7)]


def glyph_9():
    return rot180(glyph_6(), 11.0 / 2)


def glyph_question():
    l, r = 0.2, 11.4
    return [poly((l, T), (r, T, 1.6), (r, 7, RM), (l + 3.4, 7, 0.4), (l + 3.4, 8.0), (l + 0.2, 8.0), (l + 0.2, 5, 0.4), (r - 3.6, 5, 0.6),
                 (r - 3.6, 3, 0.6), (l, 3)),
            rect(-0.2, 9, 3.4, B, 0.5)]


def glyph_exclaim():
    return [rect(0.3, T, 0.3 + STEM, 8.0, 0.4), rect(0.5, 9, 4.0, B, 0.5)]


def dot(x0, y0=9.0):
    return rect(x0, y0, x0 + 3.4, y0 + 2, 0.5)


def glyph_colon():
    return [dot(0.5, 5.0), dot(0.5)]


def glyph_period():
    return [dot(0.6)]


def glyph_comma():
    return [poly((1.8, 9, 0.5), (5.8, 9, 0.5), (5.6, 11.4, 0.8), (3.4, 14.0), (1.4, 14.0), (1.8, 11.4))]


def glyph_minus():
    return [rect(0.0, 5, 6.0, 7)]


def glyph_percent():
    a, b = 7.4, 4.6
    o1 = (-0.4, T)
    o2 = (10.4, B - b)
    slash = lambda y: 3.0 + 0.62 * (B - y)
    w = 4.0
    out = [rect(o1[0], o1[1], o1[0] + a, o1[1] + b, RM), rect(o1[0] + 2.7, o1[1] + 1.6, o1[0] + a - 2.7, o1[1] + b - 1.6, 0.4),
           rect(o2[0], o2[1], o2[0] + a, o2[1] + b, RM), rect(o2[0] + 2.7, o2[1] + 1.6, o2[0] + a - 2.7, o2[1] + b - 1.6, 0.4),
           poly((slash(B), B), (slash(T), T), (slash(T) + w, T), (slash(B) + w, B))]
    return out


def glyph_plus():
    cx, cy = 4.0, 5.8
    hx, vy, bar, stem = 4.0, 3.2, 2.0, 3.6
    return [poly((cx - stem / 2, cy - vy), (cx + stem / 2, cy - vy), (cx + stem / 2, cy - bar / 2, 0.3), (cx + hx, cy - bar / 2),
                 (cx + hx, cy + bar / 2), (cx + stem / 2, cy + bar / 2, 0.3), (cx + stem / 2, cy + vy), (cx - stem / 2, cy + vy),
                 (cx - stem / 2, cy + bar / 2, 0.3), (cx - hx, cy + bar / 2), (cx - hx, cy - bar / 2), (cx - stem / 2, cy - bar / 2, 0.3))]


def glyph_apostrophe():
    return [poly((-1.2, -1, 0.5), (2.0, -1, 0.5), (1.5, 3.8), (-1.3, 3.8))]


def glyph_box():
    return [rect(-0.3, 3, 8.8, 10, 1.2)]


def glyph_slash():
    return [poly((-0.5, B), (7.6, T), (11.6, T), (3.5, B))]


def glyph_underscore():
    return [rect(1.5, 13.0, 13.5, 14.0, 0.3)]


# 59..65: the glyphs the game adds to a 59-glyph font, the same polygons as src/runtime/font_extension_glyphs.hpp (keep the two alike). The game
# leans its pictures (kLean there); these are upright, as every design: the redraw leans them by the font's slant. family.py makes the game's pictures
# from these to fit the other fonts' designs to.
ADDED = {
    59: [(7.5, 1), (4, 1), (1, 4.2), (1, 7.8), (4, 11), (7.5, 11), (7.5, 8.4), (5.4, 8.4), (4.2, 7.2), (4.2, 4.8), (5.4, 3.6), (7.5, 3.6)],
    60: [(1, 1), (4.5, 1), (7.5, 4.2), (7.5, 7.8), (4.5, 11), (1, 11), (1, 8.4), (3.1, 8.4), (4.3, 7.2), (4.3, 4.8), (3.1, 3.6), (1, 3.6)],
    61: [(1, 6), (7.5, 1), (11.5, 1), (5, 6), (11.5, 11), (7.5, 11)],
    62: [(11.5, 6), (5, 1), (1, 1), (7.5, 6), (1, 11), (5, 11)],
    63: [(1, 6), (4.2, 6), (5.2, 7.4), (9, 1), (12.4, 1), (6.6, 11), (3.8, 11)],   # tick: a check mark
    64: [(6.25, 1), (11.5, 7), (11.5, 11), (6.25, 5), (1, 11), (1, 7)],
    65: [(6.25, 11), (11.5, 5), (11.5, 1), (6.25, 7), (1, 1), (1, 5)],
}
ADDED_LEAN = 0.2


def added(index, rounded=()):
    return lambda: [poly(*[(x, y, 0.6) if i in rounded else (x, y) for i, (x, y) in enumerate(ADDED[index])])]


glyph_left_paren = added(59, (1, 2, 3, 4))
glyph_right_paren = added(60, (1, 2, 3, 4))
glyph_left_angle = added(61)
glyph_right_angle = added(62)
glyph_tick = added(63)
glyph_up_arrow = added(64)
glyph_down_arrow = added(65)


def glyph_dollar():
    l, r = 0.2, 10.8
    top, bottom = 2.2, 9.8
    c0, c1 = 4.5, 6.5                                    # the bar, above and below the S
    s = s_shape(l, r, top, bottom, inset=3.6, r_out=2.4)
    # the bar's ends set into the S's top and bottom edges: top edge runs right to left from s[-1] to s[0] in reverse
    pts = poly(*s)
    bottom_i = pts.index((l, bottom, SQ))
    pts[bottom_i:bottom_i] = [(c1, bottom, 0.2), (c1, bottom + 1.2, 0.3), (c0, bottom + 1.2, 0.3), (c0, bottom, 0.2)]
    pts.insert(0, (c0, top, 0.2))
    pts.insert(0, (c0, top - 1.2, 0.3))
    pts.insert(0, (c1, top - 1.2, 0.3))
    pts.insert(0, (c1, top, 0.2))
    return [poly(*pts)]


def umlaut(base, centre, y0=-1.1, h=1.1):
    return base + [rect(centre - 2.3, y0, centre - 0.7, y0 + h, 0.3), rect(centre + 0.7, y0, centre + 2.3, y0 + h, 0.3)]


def glyph_C_cedilla():
    pts = c_shape(-0.9, 11.3, 10.8)
    pts[3:3] = [(5.2, B, 0.2), (4.6, 13.8, 0.3), (6.6, 13.8, 0.3), (7.2, B, 0.2)]
    return [poly(*pts)]


def glyph_E_acute():
    return [poly(*e_shape(0.3, 12.2, 11.6, 12.0)), poly((5.0, 0.0, 0.3), (7.0, 0.0, 0.3), (9.2, -1.2, 0.3), (7.2, -1.2, 0.3))]


def glyph_E_circumflex():
    return [poly(*e_shape(0.3, 12.2, 11.6, 12.0)), poly((3.6, 0.0, 0.2), (5.4, -2.0, 0.3), (7.6, -2.0, 0.3), (9.0, 0.0, 0.2), (7.4, 0.0, 0.2),
                                                        (6.5, -0.9, 0.3), (5.6, 0.0, 0.2))]


def glyph_OE():
    l = -1.0
    return [poly((21.2, T), (l, T, RO), (l, B, RO), (20.9, B), (20.9, 9), (13.6, 9, 0.4), (13.6, 7, 0.4), (21.0, 7), (21.0, 5), (13.6, 5, 0.4),
                 (13.6, 3, 0.4), (21.2, 3)),
            rect(l + STEM, 3, 13.6 - STEM, 9, RI)]


def glyph_sharp_s():
    l, r = 0.4, 12.4
    s = r - STEM
    return [poly((l, B), (l, T, RM), (r, T, RM), (r, B, 2.6), (4.9, B), (4.9, 9), (s, 9, 0.8), (s, 7, 0.5), (5.1, 7), (5.1, 5), (s, 5, 0.5),
                 (s, 3, 0.8), (l + STEM, 3, 0.4), (l + STEM, B))]


GLYPHS = [
    (0, "A", glyph_A), (1, "B", glyph_B), (2, "C", glyph_C), (3, "D", glyph_D), (4, "E", glyph_E), (5, "F", glyph_F), (6, "G", glyph_G),
    (7, "H", glyph_H), (8, "I", glyph_I), (9, "J", glyph_J), (10, "K", glyph_K), (11, "L", glyph_L), (12, "M", glyph_M), (13, "N", glyph_N),
    (14, "O", glyph_O), (15, "P", glyph_P), (16, "Q", glyph_Q), (17, "R", glyph_R), (18, "S", glyph_S), (19, "T", glyph_T), (20, "U", glyph_U),
    (21, "V", glyph_V), (22, "W", glyph_W), (23, "X", glyph_X), (24, "Y", glyph_Y), (25, "Z", glyph_Z),
    (26, "0", glyph_0), (27, "1", glyph_1), (28, "2", glyph_2), (29, "3", glyph_3), (30, "4", glyph_4), (31, "5", glyph_5), (32, "6", glyph_6),
    (33, "7", glyph_7), (34, "8", glyph_8), (35, "9", glyph_9),
    (36, "?", glyph_question), (37, "!", glyph_exclaim), (38, "colon", glyph_colon), (39, "period", glyph_period), (40, "comma", glyph_comma),
    (41, "minus", glyph_minus), (42, "%", glyph_percent), (43, "+", glyph_plus), (44, "apostrophe", glyph_apostrophe), (45, "box", glyph_box),
    (46, "/", glyph_slash), (47, "$", glyph_dollar), (48, "_", glyph_underscore),
    (59, "(", glyph_left_paren), (60, ")", glyph_right_paren), (61, "<", glyph_left_angle), (62, ">", glyph_right_angle), (63, "tick", glyph_tick),
    (64, "up", glyph_up_arrow), (65, "down", glyph_down_arrow),
    (49, "A umlaut", lambda: umlaut(glyph_A(), 6.8)), (50, "C cedilla", glyph_C_cedilla), (51, "E acute", glyph_E_acute),
    (52, "E circumflex", glyph_E_circumflex), (53, "U umlaut", lambda: umlaut(glyph_U(), 4.8)), (54, "OE", glyph_OE),
    (55, "A umlaut", lambda: umlaut(glyph_A(), 7.3)), (56, "O umlaut", lambda: umlaut(glyph_O(), 6.3)),
    (57, "U umlaut", lambda: umlaut(glyph_U(), 5.3)), (58, "sharp s", glyph_sharp_s),
]


def block():
    lines = [BEGIN]
    for index, name, make in GLYPHS:
        lines.append(f"glyph {index} {name}: draw " + " ".join(path(loop) for loop in make()))
    lines.append(END)
    return "\n".join(lines) + "\n"


def main():
    text = block()
    if "--print" in sys.argv[1:]:
        sys.stdout.write(text)
        return
    old = HINTS.read_text(encoding="utf-8")
    pattern = re.compile(re.escape(BEGIN) + r".*?" + re.escape(END) + r"\n", re.DOTALL)
    new = pattern.sub(lambda _m: text, old) if pattern.search(old) else old.rstrip("\n") + "\n" + text
    with open(HINTS, "w", encoding="utf-8", newline="\n") as f:
        f.write(new)
    print(f"{HINTS}: {len(GLYPHS)} glyphs drawn")


if __name__ == "__main__":
    main()
