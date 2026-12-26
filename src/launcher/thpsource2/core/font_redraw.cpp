// THPSource2 launcher: a font's glyphs redrawn as clean outlines in the font's style (plans fonts.md F4)
#include "font_redraw.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <cstdio>
#include <functional>
#include <sstream>

namespace thpsource2::font_redraw {

namespace {

constexpr double kPi = 3.14159265358979323846;

struct P {
    double x = 0, y = 0;
};
P operator+(P a, P b) { return {a.x + b.x, a.y + b.y}; }
P operator-(P a, P b) { return {a.x - b.x, a.y - b.y}; }
P operator*(P a, double s) { return {a.x * s, a.y * s}; }
double dot(P a, P b) { return a.x * b.x + a.y * b.y; }
double cross(P a, P b) { return a.x * b.y - a.y * b.x; }
double len(P a) { return std::sqrt(dot(a, a)); }
P unit(P a) {
    const double l = len(a);
    return l > 1e-12 ? a * (1 / l) : P{1, 0};
}

// The points a loop's outline passes through, in order: the middle of every unit edge (so a run of 1-pixel stairs is the diagonal they stand
// for), and a corner itself where both its runs are 2 pixels or longer (a real corner). `forced` marks the corners at the ends of a horizontal
// run of `flats` pixels or more (`flats` 0: none): the simplification keeps them whatever the tolerance, so a flat top or bar stays flat to its end
std::vector<P> midpoints(const std::vector<std::pair<int, int>>& corners, int flats, int top, int bottom, std::vector<bool>& forced) {
    std::vector<P> out;
    forced.clear();
    const std::size_t n = corners.size();
    auto run = [&](std::size_t from) {
        const auto [ax, ay] = corners[from % n];
        const auto [bx, by] = corners[(from + 1) % n];
        return std::abs(bx - ax) + std::abs(by - ay);
    };
    // the way the outline turns at corner k: +1 or -1
    auto turn = [&](std::size_t k) {
        const auto [px, py] = corners[(k + n - 1) % n];
        const auto [cx, cy] = corners[k % n];
        const auto [nx, ny] = corners[(k + 1) % n];
        return (cx - px) * (ny - cy) - (cy - py) * (nx - cx) > 0 ? 1 : -1;
    };
    // a flat: a horizontal run of `flats` or more; or of 3 or more on the body's top or bottom line (a foot, a stroke's flat top), or whose
    // two ends turn the same way (a plateau or a trough: a notch's floor, G's counter; a stair's step turns one way then the other)
    auto flat = [&](std::size_t from) {
        const int y = corners[from % n].second;
        if (flats <= 0 || y != corners[(from + 1) % n].second) return false;
        return run(from) >= flats || (run(from) >= 3 && (y == top || y == bottom || turn(from) == turn(from + 1)));
    };
    // pinned corners: both ends of a flat run, and where a flat run's end is cut off by one 1-pixel step (a 45-degree cut) before an upright
    // run of 2 or more, that run's end at the cut (else the cut and the upright side are one leaning line: Z's left end leant backwards)
    std::vector<bool> pin(n, false);
    for (std::size_t k = 0; k < n; ++k) {
        if (!flat(k)) continue;
        pin[k] = pin[(k + 1) % n] = true;
        if (n < 8) continue;
        if (run(k + 1) == 1 && run(k + 2) == 1 && run(k + 3) >= 2) pin[(k + 3) % n] = true;
        if (run(k + n - 1) == 1 && run(k + n - 2) == 1 && run(k + n - 3) >= 2) pin[(k + n - 2) % n] = true;
    }
    for (std::size_t k = 0; k < n; ++k) {
        const auto [ax, ay] = corners[k];
        const auto [bx, by] = corners[(k + 1) % n];
        const bool pinned = pin[k];
        if ((run(k + n - 1) >= 2 && run(k) >= 2) || pinned) {
            out.push_back({static_cast<double>(ax), static_cast<double>(ay)});
            forced.push_back(pinned);
        }
        const int steps = run(k);
        const int dx = (bx > ax) - (bx < ax), dy = (by > ay) - (by < ay);
        for (int i = 0; i < steps; ++i) {
            out.push_back({ax + dx * (i + 0.5), ay + dy * (i + 0.5)});
            forced.push_back(false);
        }
    }
    return out;
}

double distance_to_segment(P p, P a, P b) {
    const P ab = b - a;
    const double l2 = dot(ab, ab);
    const double t = l2 > 0 ? std::clamp(dot(p - a, ab) / l2, 0.0, 1.0) : 0.0;
    return len(p - (a + ab * t));
}

// Douglas-Peucker over a closed polygon: the indices kept, in order. The forced points are kept and split the loop into sections
std::vector<int> simplify(const std::vector<P>& pts, double tol, const std::vector<bool>& forced) {
    const int n = static_cast<int>(pts.size());
    std::vector<int> out;
    if (n < 4) {
        for (int i = 0; i < n; ++i) out.push_back(i);
        return out;
    }
    std::vector<bool> keep(static_cast<std::size_t>(n), false);
    auto at = [&](int i) { return pts[static_cast<std::size_t>(i % n)]; };
    std::vector<int> pins;
    for (int i = 0; i < n; ++i) {
        if (forced[static_cast<std::size_t>(i)]) pins.push_back(i);
    }
    std::vector<std::pair<int, int>> todo;
    if (pins.empty()) {
        int far = 0;
        for (int i = 1; i < n; ++i) {
            if (len(pts[static_cast<std::size_t>(i)] - pts[0]) > len(pts[static_cast<std::size_t>(far)] - pts[0])) far = i;
        }
        keep[0] = keep[static_cast<std::size_t>(far)] = true;
        todo = {{0, far}, {far, n}};
    } else {
        for (std::size_t k = 0; k < pins.size(); ++k) {
            keep[static_cast<std::size_t>(pins[k])] = true;
            const int next = k + 1 < pins.size() ? pins[k + 1] : pins[0] + n;
            todo.emplace_back(pins[k], next);
        }
    }
    while (!todo.empty()) {
        const auto [a, b] = todo.back();
        todo.pop_back();
        double worst = -1;
        int pick = -1;
        for (int k = a + 1; k < b; ++k) {
            const double d = distance_to_segment(at(k), at(a), at(b));
            if (d > worst) worst = d, pick = k;
        }
        if (pick >= 0 && worst > tol) {
            keep[static_cast<std::size_t>(pick % n)] = true;
            todo.emplace_back(a, pick);
            todo.emplace_back(pick, b);
        }
    }
    for (int i = 0; i < n; ++i) {
        if (keep[static_cast<std::size_t>(i)]) out.push_back(i);
    }
    return out;
}

struct Line {
    P c, d;   // a point and the unit direction (along the loop)
    double lean = 0;
};

P project(const Line& l, P p) { return l.c + l.d * dot(p - l.c, l.d); }

bool intersect(const Line& a, const Line& b, P& out) {
    const double den = cross(a.d, b.d);
    if (std::abs(den) < 1e-6) return false;
    out = a.c + a.d * (cross(b.c - a.c, b.d) / den);
    return true;
}

// The straight line through points (principal axis), fitted again without the end points more than a quarter pixel off it, then snapped: horizontal within 10 degrees, upright or the slant within a lean of 0.15
Line axis(const std::vector<P>& pts, P chord) {
    P c{0, 0};
    for (P p : pts) c = c + p;
    c = c * (1.0 / static_cast<double>(pts.size()));
    double sxx = 0, sxy = 0, syy = 0;
    for (P p : pts) {
        const P q = p - c;
        sxx += q.x * q.x, sxy += q.x * q.y, syy += q.y * q.y;
    }
    const double angle = 0.5 * std::atan2(2 * sxy, sxx - syy);
    P d{std::cos(angle), std::sin(angle)};
    if (dot(d, chord) < 0) d = d * -1;
    Line line{c, d, 0};
    if (std::abs(d.y) > std::abs(d.x)) line.lean = d.x / d.y;
    return line;
}

double worst_off(const Line& l, const std::vector<P>& pts) {
    double worst = 0;
    for (P p : pts) worst = std::max(worst, std::abs(cross(l.d, p - l.c)));
    return worst;
}

Line fit_line(const std::vector<P>& pts, P chord, bool snap, double slant, bool italic) {
    // drop an end point while it is more than a quarter pixel off (a corner's point on the next side); the stair's own points stay, or the
    // line would lean towards the stair's upright runs
    std::vector<P> kept(pts);
    Line line = axis(kept, chord);
    for (int dropped = 0; dropped < 4 && kept.size() >= 4; ++dropped) {
        const double front = std::abs(cross(line.d, kept.front() - line.c)), back = std::abs(cross(line.d, kept.back() - line.c));
        if (std::max(front, back) <= 0.25) break;
        if (front >= back) {
            kept.erase(kept.begin());
        } else {
            kept.pop_back();
        }
        line = axis(kept, chord);
    }
    if (!snap) return line;
    const P d = line.d;
    if (std::abs(d.y) < std::abs(d.x) * std::tan(10 * kPi / 180)) {
        line.d = {d.x > 0 ? 1.0 : -1.0, 0};
        line.lean = 0;
    } else if (std::abs(d.y) > std::abs(d.x)) {
        const double to_slant = std::abs(line.lean - slant), to_upright = std::abs(line.lean);
        // italic: nothing stands upright, an edge between upright and the slant, near the slant or all but upright leans at the slant (one
        // leaning the other way, A's right leg, keeps its lean)
        const bool between = (line.lean - slant) * line.lean <= 0;
        if (italic && (between || to_slant < 0.15 || to_upright < 0.06)) {
            const double sy = d.y > 0 ? 1.0 : -1.0;
            line.d = unit({slant * sy, sy});
            line.lean = slant;
        } else if (italic) {
            // leaning the other way: as fitted
        } else if (std::min(to_slant, to_upright) < 0.15) {
            const double lean = to_slant <= to_upright ? slant : 0.0;
            const double sy = d.y > 0 ? 1.0 : -1.0;
            line.d = unit({lean * sy, sy});
            line.lean = lean;
        }
    }
    return line;
}

void add_line(Loop& out, P a, P b) {
    if (len(b - a) < 1e-9) return;
    Piece p;
    p.x0 = a.x, p.y0 = a.y, p.x3 = b.x, p.y3 = b.y;
    p.x1 = a.x + (b.x - a.x) / 3, p.y1 = a.y + (b.y - a.y) / 3;
    p.x2 = a.x + (b.x - a.x) * 2 / 3, p.y2 = a.y + (b.y - a.y) * 2 / 3;
    p.line = true;
    out.push_back(p);
}

void add_cubic(Loop& out, P a, P c1, P c2, P b) {
    Piece p{a.x, a.y, c1.x, c1.y, c2.x, c2.y, b.x, b.y, false};
    out.push_back(p);
}

// A smooth curve through pts (Hermite with tangents from the neighbours), leaving along t0 and arriving along t1; a corner point breaks the tangent
void add_curve(Loop& out, const std::vector<P>& pts, P t0, P t1, const std::vector<bool>& corner) {
    const std::size_t n = pts.size();
    if (n < 2) return;
    std::vector<P> tin(n), tout(n);
    tout[0] = tin[0] = t0;
    tin[n - 1] = tout[n - 1] = t1;
    for (std::size_t i = 1; i + 1 < n; ++i) {
        if (corner[i]) {
            tin[i] = unit(pts[i] - pts[i - 1]);
            tout[i] = unit(pts[i + 1] - pts[i]);
        } else {
            tin[i] = tout[i] = unit(pts[i + 1] - pts[i - 1]);
        }
    }
    for (std::size_t i = 0; i + 1 < n; ++i) {
        const double l = len(pts[i + 1] - pts[i]) / 3;
        add_cubic(out, pts[i], pts[i] + tout[i] * l, pts[i + 1] - tin[i + 1] * l, pts[i + 1]);
    }
}

bool listed(const std::vector<std::pair<int, int>>& list, int loop, int vertex) {
    return std::find(list.begin(), list.end(), std::make_pair(loop, vertex)) != list.end();
}

const GlyphHints& hints_of(const Hints& hints, int glyph) {
    static const GlyphHints none;
    const auto it = hints.glyphs.find(glyph);
    return it == hints.glyphs.end() ? none : it->second;
}

std::vector<Loop> fit_impl(const vector_font::Glyph& glyph, const font_style::Style& style, const Hints& hints, double slant, bool snap,
                           std::string* dump, std::vector<std::pair<double, double>>* leans) {
    std::vector<Loop> shape;
    const GlyphHints& gh = hints_of(hints, glyph.index);
    const double tol = gh.tol > 0 ? gh.tol : hints.tol;
    std::vector<std::uint8_t> mask(glyph.psx.size());
    for (std::size_t i = 0; i < mask.size(); ++i) mask[i] = glyph.psx[i] != 0 && !font_style::is_rim(style, glyph.psx[i]);
    if (gh.notches) {   // a pixel outside the body with the body on three of its four sides is filled (a 1-pixel notch drew as a slot)
        const std::vector<std::uint8_t> was(mask);
        auto in = [&](int x, int y) { return x >= 0 && y >= 0 && x < glyph.width && y < glyph.height && was[static_cast<std::size_t>(y * glyph.width + x)] != 0; };
        for (int y = 0; y < glyph.height; ++y) {
            for (int x = 0; x < glyph.width; ++x) {
                if (!in(x, y) && in(x - 1, y) + in(x + 1, y) + in(x, y - 1) + in(x, y + 1) >= 3) mask[static_cast<std::size_t>(y * glyph.width + x)] = 1;
            }
        }
    }
    const auto loops = vector_font::pixel_loops(glyph.width, glyph.height, mask);
    int body_top = glyph.height, body_bottom = 0;   // the body's top and bottom lines (pixel edges)
    for (int y = 0; y < glyph.height; ++y) {
        for (int x = 0; x < glyph.width; ++x) {
            if (mask[static_cast<std::size_t>(y * glyph.width + x)] == 0) continue;
            body_top = std::min(body_top, y), body_bottom = std::max(body_bottom, y + 1);
        }
    }
    for (int li = 0; li < static_cast<int>(loops.size()); ++li) {
        std::vector<bool> forced;
        const std::vector<P> pts = midpoints(loops[static_cast<std::size_t>(li)], hints.flats, body_top, body_bottom, forced);
        std::vector<int> keep = simplify(pts, tol, forced);
        const int n = static_cast<int>(pts.size());
        auto span = [&](int from, int to) {   // the points from kept index `from` to `to`, around the loop
            std::vector<P> run;
            if (to <= from) to += n;
            for (int i = from; i <= to; ++i) run.push_back(pts[static_cast<std::size_t>(i % n)]);
            return run;
        };
        // two pieces whose points lie on one line (within tol) are one piece: a stair the split cut in two
        while (keep.size() > 3) {
            const int mk = static_cast<int>(keep.size());
            double best = tol;
            int drop = -1;
            for (int k = 0; k < mk; ++k) {
                if (forced[static_cast<std::size_t>(keep[static_cast<std::size_t>(k)])]) continue;
                const int a = keep[static_cast<std::size_t>((k + mk - 1) % mk)], b = keep[static_cast<std::size_t>((k + 1) % mk)];
                const auto run = span(a, b);
                const P chord = run.back() - run.front();
                const double off = worst_off(axis(run, chord), run);
                if (off < best) best = off, drop = k;
            }
            if (drop < 0) break;
            keep.erase(keep.begin() + drop);
        }
        // dent: a vertex added at the middle point of a piece (numbered as before the dent), later moved inward; the vertices after it renumber
        std::vector<std::pair<int, double>> dents;   // (point index, depth)
        for (const auto& [at, depth] : gh.dent) {
            const int mk = static_cast<int>(keep.size());
            if (at.first != li || at.second < 0 || at.second >= mk) continue;
            const int a = keep[static_cast<std::size_t>(at.second)], b = keep[static_cast<std::size_t>((at.second + 1) % mk)];
            dents.emplace_back((a + ((b - a + n) % n) / 2) % n, depth);
        }
        // straight: the vertices between V and W dropped (numbered as before the dent and straight hints), the piece V-W one line between them
        std::vector<std::pair<int, int>> chords;   // (point index, point index)
        for (const auto& [from, to] : gh.straight) {
            const int mk = static_cast<int>(keep.size());
            if (from.first != li || to.first != li || from.second < 0 || to.second < 0 || from.second >= mk || to.second >= mk) continue;
            chords.emplace_back(keep[static_cast<std::size_t>(from.second)], keep[static_cast<std::size_t>(to.second)]);
        }
        for (const auto& [pa, pb] : chords) {
            const int span_ab = (pb - pa + n) % n;
            keep.erase(std::remove_if(keep.begin(), keep.end(), [&](int i) { const int d = (i - pa + n) % n; return d > 0 && d < span_ab; }), keep.end());
        }
        for (const auto& [index, depth] : dents) keep.push_back(index);
        std::sort(keep.begin(), keep.end());
        keep.erase(std::unique(keep.begin(), keep.end()), keep.end());
        const int m = static_cast<int>(keep.size());
        std::vector<P> v(static_cast<std::size_t>(m));
        std::vector<bool> dented(static_cast<std::size_t>(m), false);
        for (int k = 0; k < m; ++k) v[static_cast<std::size_t>(k)] = pts[static_cast<std::size_t>(keep[static_cast<std::size_t>(k)])];
        for (const auto& [index, depth] : dents) {
            const int k = static_cast<int>(std::find(keep.begin(), keep.end(), index) - keep.begin());
            if (k >= m) continue;
            const P before = v[static_cast<std::size_t>((k + m - 1) % m)], after = v[static_cast<std::size_t>((k + 1) % m)];
            P nrm = unit(P{-(after - before).y, (after - before).x});
            const P probe = v[static_cast<std::size_t>(k)] + nrm * 0.7;
            const int px = static_cast<int>(std::floor(probe.x)), py = static_cast<int>(std::floor(probe.y));
            const bool in = px >= 0 && py >= 0 && px < glyph.width && py < glyph.height &&
                            mask[static_cast<std::size_t>(py * glyph.width + px)] != 0;
            if (!in) nrm = nrm * -1;   // inward: into the body
            v[static_cast<std::size_t>(k)] = v[static_cast<std::size_t>(k)] + nrm * depth;
            dented[static_cast<std::size_t>(k)] = true;
        }
        Loop loop;
        if (m < 3) {   // a hole or dot of a pixel or two: a smooth ring through all its points (simplified, it would be a line of no area)
            std::vector<P> ring(pts);
            ring.push_back(pts[0]);
            const P t = unit(pts[1] - pts[pts.size() - 1]);
            add_curve(loop, ring, t, t, std::vector<bool>(ring.size(), false));
            if (dump) *dump += "  " + std::to_string(li) + ".* small, " + std::to_string(pts.size()) + " points\n";
            shape.push_back(std::move(loop));
            continue;
        }
        // the edges and their lines
        std::vector<bool> edge(static_cast<std::size_t>(m), false);
        std::vector<Line> lines(static_cast<std::size_t>(m));
        std::vector<bool> pinned_line(static_cast<std::size_t>(m), false);   // a dent's piece: its line is not made parallel to others
        for (int k = 0; k < m; ++k) {
            const P a = v[static_cast<std::size_t>(k)], b = v[static_cast<std::size_t>((k + 1) % m)];
            const bool soft = listed(gh.smooth, li, k) || listed(gh.smooth, li, (k + 1) % m);
            // a dent's two pieces: straight lines through the dent (a shallow V, crisp; as curves the side waved)
            const bool by_dent = dented[static_cast<std::size_t>(k)] || dented[static_cast<std::size_t>((k + 1) % m)];
            const bool chord = std::find(chords.begin(), chords.end(), std::make_pair(keep[static_cast<std::size_t>(k)], keep[static_cast<std::size_t>((k + 1) % m)])) != chords.end();
            if ((by_dent && !soft) || chord) {
                edge[static_cast<std::size_t>(k)] = true;
                pinned_line[static_cast<std::size_t>(k)] = true;
                Line& l = lines[static_cast<std::size_t>(k)];
                l.c = a, l.d = unit(b - a);
                l.lean = std::abs(l.d.y) > std::abs(l.d.x) ? l.d.x / l.d.y : 0;
                continue;
            }
            // a piece of a bowl turns a little at both ends: an edge is long, or ends in a real turn (70 degrees)
            // the sides before and after, across a corner cut (a piece no longer than `chamfer`) to the side beyond it
            auto vat = [&](int i) { return v[static_cast<std::size_t>(((i % m) + m) % m)]; };
            const P before = len(a - vat(k - 1)) <= hints.chamfer ? vat(k - 1) - vat(k - 2) : a - vat(k - 1);
            const P after = len(vat(k + 2) - b) <= hints.chamfer ? vat(k + 3) - vat(k + 2) : vat(k + 2) - b;
            auto turn_deg = [](P u, P w) { return std::acos(std::clamp(dot(unit(u), unit(w)), -1.0, 1.0)) * 180 / kPi; };
            const double end_turn = std::max(turn_deg(before, b - a), turn_deg(b - a, after));
            const bool stem = listed(gh.stem, li, k);
            if (!stem && (len(b - a) < hints.long_edge || soft || (len(b - a) < hints.straight && end_turn < 70))) continue;
            // bowls round: a short cut at about 45 degrees between two edges at about a right angle is a bowl's corner, drawn round
            if (!stem && hints.bowls > 0 && len(b - a) <= hints.bowls) {
                const P d = unit(b - a);
                const double slope = std::abs(std::atan2(std::abs(d.y), std::abs(d.x)) * 180 / kPi);
                const double across = turn_deg(before, after);
                if (slope > 25 && slope < 65 && across > 60 && across < 120 && turn_deg(before, b - a) < 65 && turn_deg(b - a, after) < 65 &&
                    !listed(gh.sharp, li, k) && !listed(gh.sharp, li, (k + 1) % m)) {
                    continue;
                }
            }
            edge[static_cast<std::size_t>(k)] = true;
            const std::vector<P> run = span(keep[static_cast<std::size_t>(k)], keep[static_cast<std::size_t>((k + 1) % m)]);
            lines[static_cast<std::size_t>(k)] = fit_line(run, b - a, snap, slant, hints.italic);
            if (stem) {   // stem: at the font's slant whatever the points say
                Line& l = lines[static_cast<std::size_t>(k)];
                const double sy = (b - a).y >= 0 ? 1.0 : -1.0;
                l.d = unit({slant * sy, sy});
                l.lean = slant;
            }
            if (listed(gh.flat, li, k)) {   // flat: level whatever the points say
                Line& l = lines[static_cast<std::size_t>(k)];
                l.d = {l.d.x >= 0 ? 1.0 : -1.0, 0};
                l.lean = 0;
            }
            if (leans && std::abs(b.y - a.y) >= 4 && std::abs(lines[static_cast<std::size_t>(k)].lean) < 0.7 &&
                std::abs(b.y - a.y) > std::abs(b.x - a.x)) {
                leans->emplace_back(lines[static_cast<std::size_t>(k)].lean, len(b - a));
            }
        }
        // a diagonal stroke's two sides are parallel: diagonal edges within `parallel` degrees of each other take their length-weighted mean angle
        // (the stair's ends lean each fitted side its own way: Z's diagonal tapered)
        if (snap && hints.parallel > 0) {
            auto undirected = [](P d) {   // 0..180 degrees
                double a = std::atan2(d.y, d.x) * 180 / kPi;
                if (a < 0) a += 180;
                if (a >= 180) a -= 180;
                return a;
            };
            auto diagonal = [&](int k) {
                const double a = undirected(lines[static_cast<std::size_t>(k)].d);
                return edge[static_cast<std::size_t>(k)] && !pinned_line[static_cast<std::size_t>(k)] && a > 12 && a < 168 && std::abs(a - 90) > 4 &&
                       std::abs(lines[static_cast<std::size_t>(k)].lean - slant) > 1e-9;
            };
            std::vector<int> group(static_cast<std::size_t>(m));
            for (int k = 0; k < m; ++k) group[static_cast<std::size_t>(k)] = k;
            std::function<int(int)> root = [&](int k) { return group[static_cast<std::size_t>(k)] == k ? k : root(group[static_cast<std::size_t>(k)]); };
            for (int a = 0; a < m; ++a) {
                for (int b = a + 1; b < m; ++b) {
                    if (!diagonal(a) || !diagonal(b)) continue;
                    double diff = std::abs(undirected(lines[static_cast<std::size_t>(a)].d) - undirected(lines[static_cast<std::size_t>(b)].d));
                    diff = std::min(diff, 180 - diff);
                    if (diff < hints.parallel) group[static_cast<std::size_t>(root(a))] = root(b);
                }
            }
            for (int r = 0; r < m; ++r) {
                // the mean of the doubled angles (an undirected direction), weighted by length
                double sx = 0, sy = 0;
                int members = 0;
                for (int k = 0; k < m; ++k) {
                    if (!diagonal(k) || root(k) != r) continue;
                    const double w = len(v[static_cast<std::size_t>((k + 1) % m)] - v[static_cast<std::size_t>(k)]);
                    const double a = 2 * undirected(lines[static_cast<std::size_t>(k)].d) * kPi / 180;
                    sx += w * std::cos(a), sy += w * std::sin(a);
                    ++members;
                }
                if (members < 2) continue;
                const double mean = 0.5 * std::atan2(sy, sx);
                const P d{std::cos(mean), std::sin(mean)};
                for (int k = 0; k < m; ++k) {
                    if (!diagonal(k) || root(k) != r) continue;
                    Line& l = lines[static_cast<std::size_t>(k)];
                    l.d = dot(d, l.d) >= 0 ? d : d * -1;
                    if (std::abs(l.d.y) > std::abs(l.d.x)) l.lean = l.d.x / l.d.y;
                }
            }
        }
        if (dump) {
            char text[96];
            for (int k = 0; k < m; ++k) {
                const P d = lines[static_cast<std::size_t>(k)].d;
                std::snprintf(text, sizeof text, "  %d.%d %.1f %.1f%s", li, k, v[static_cast<std::size_t>(k)].x, v[static_cast<std::size_t>(k)].y,
                              edge[static_cast<std::size_t>(k)] ? " edge" : "");
                *dump += text;
                if (edge[static_cast<std::size_t>(k)]) {   // the edge's angle, degrees from rightward, y down
                    std::snprintf(text, sizeof text, " %.0f", std::atan2(d.y, d.x) * 180 / kPi);
                    *dump += text;
                }
                std::snprintf(text, sizeof text, "\n");
                *dump += text;
            }
        }
        std::vector<int> edges;
        for (int k = 0; k < m; ++k) {
            if (edge[static_cast<std::size_t>(k)]) edges.push_back(k);
        }
        if (edges.empty()) {   // one smooth closed curve through the vertices
            std::vector<P> ring(v);
            ring.push_back(v[0]);
            const P t = unit(v[1] - v[static_cast<std::size_t>(m - 1)]);
            std::vector<bool> corner(ring.size(), false);
            for (int k = 1; k < m; ++k) corner[static_cast<std::size_t>(k)] = listed(gh.sharp, li, k);
            add_curve(loop, ring, t, t, corner);
            shape.push_back(std::move(loop));
            continue;
        }
        // each edge's start and end, and what joins it to the next edge
        const std::size_t ne = edges.size();
        std::vector<P> start(static_cast<std::size_t>(m)), end(static_cast<std::size_t>(m));
        std::vector<Loop> joint(ne);
        for (std::size_t ei = 0; ei < ne; ++ei) {
            const int k = edges[ei], j = edges[(ei + 1) % ne];
            const Line& lk = lines[static_cast<std::size_t>(k)];
            const Line& lj = lines[static_cast<std::size_t>(j)];
            const int gap = j == k ? m - 1 : (j - k - 1 + m) % m;   // pieces between the two edges
            const int first = (k + 1) % m;                          // the vertex where edge k ends
            const P vk = v[static_cast<std::size_t>(first)], vj = v[static_cast<std::size_t>(j)];
            const double turn = std::acos(std::clamp(dot(lk.d, lj.d), -1.0, 1.0)) * 180 / kPi;
            P x;
            const bool crosses = intersect(lk, lj, x);
            bool any_round = false, any_sharp = false;
            for (int s = 0; s <= gap; ++s) {
                any_round = any_round || listed(gh.round, li, (first + s) % m);
                any_sharp = any_sharp || listed(gh.sharp, li, (first + s) % m);
            }
            if (hints.round_corners && !any_sharp) any_round = true;
            P a = project(lk, vk), b = project(lj, vj);
            Loop& out = joint[ei];
            // the corner's radius, at most 0.45 of either edge so two fillets on one edge never overlap
            const double edge_k = len(vk - v[static_cast<std::size_t>(k)]), edge_j = len(v[static_cast<std::size_t>((j + 1) % m)] - vj);
            const double radius = gh.radius > 0 ? gh.radius : hints.radius;
            const double r = std::min({radius, 0.45 * edge_k, 0.45 * edge_j});
            auto fillet = [&](P corner) {
                a = corner - lk.d * r;
                b = corner + lj.d * r;
                add_cubic(out, a, a + lk.d * (r * 0.55), b - lj.d * (r * 0.55), b);
            };
            const P middle = (a + b) * 0.5;
            const bool bowl = hints.bowls > 0 && gap >= 1 && gap <= 2 && crosses && turn > 60 && turn < 120 && !any_sharp &&
                              len(b - a) >= 1.5 && len(x - middle) < hints.bowls && dot(x - a, lk.d) > 0 && dot(b - x, lj.d) > 0;
            if (bowl) {
                if (gh.radius > 0) {   // a rounder bowl: the curve starts further back along both edges
                    a = a - lk.d * std::min(gh.radius, 0.45 * edge_k);
                    b = b + lj.d * std::min(gh.radius, 0.45 * edge_j);
                }
                add_cubic(out, a, a + (x - a) * 0.55, b + (x - b) * 0.55, b);   // a bowl's corner: round from edge to edge
            } else if (gap == 0) {
                if (crosses && turn > 20 && len(x - vk) < 2.5) {
                    if (any_round) {
                        fillet(x);
                    } else {
                        a = b = x;
                    }
                } else {
                    add_line(out, a, b);
                }
            } else if (gap == 1 && crosses && turn >= 45 && len(x - middle) < 1.5 && !any_round &&
                       (any_sharp || len(b - a) <= hints.chamfer)) {
                a = b = x;   // a pixel corner cut off: the corner itself
            } else if (gap == 1 && crosses && turn >= 45 && len(x - middle) < 1.5 && any_round) {
                fillet(x);
            } else {
                std::vector<P> run{a};
                std::vector<bool> corner{false};
                for (int s = 1; s < gap; ++s) {
                    const int vi = (first + s) % m;
                    run.push_back(v[static_cast<std::size_t>(vi)]);
                    corner.push_back(listed(gh.sharp, li, vi));
                }
                run.push_back(b);
                corner.push_back(false);
                add_curve(out, run, lk.d, lj.d, corner);
            }
            end[static_cast<std::size_t>(k)] = a;
            start[static_cast<std::size_t>(j)] = b;
        }
        for (std::size_t ei = 0; ei < ne; ++ei) {
            const int k = edges[ei];
            add_line(loop, start[static_cast<std::size_t>(k)], end[static_cast<std::size_t>(k)]);
            loop.insert(loop.end(), joint[ei].begin(), joint[ei].end());
        }
        shape.push_back(std::move(loop));
    }
    // grow: a loop moved outward from its centre by the amount (a hole made larger, a dot made bigger)
    for (const auto& [l, d] : gh.grow) {
        if (l >= static_cast<int>(shape.size())) continue;
        Loop& loop = shape[static_cast<std::size_t>(l)];
        P c{0, 0};
        for (const Piece& p : loop) c = c + P{p.x0, p.y0};
        c = c * (1.0 / static_cast<double>(std::max<std::size_t>(1, loop.size())));
        auto move = [&](double& x, double& y) {
            const P q = P{x, y} + unit(P{x, y} - c) * d;
            x = q.x, y = q.y;
        };
        for (Piece& p : loop) move(p.x0, p.y0), move(p.x1, p.y1), move(p.x2, p.y2), move(p.x3, p.y3);
    }
    // nothing above the body's top row or below its bottom row (a curve's overshoot made a letter stand higher or lower than its neighbours),
    // nor outside the picture's columns (9's right side, leaning at the slant, left it). A line that crosses the top or bottom is cut where it
    // crosses, keeping its slope (two sides meeting in a spike above the top get a flat top); a curve's points and controls are clamped, so it
    // stays inside; where two pieces no longer meet, a line joins them
    if (body_top < body_bottom) {
        const double lo = body_top, hi = body_bottom;
        auto clamp_point = [&](double& x, double& y) {
            y = std::clamp(y, lo, hi);
            x = std::clamp(x, 0.0, static_cast<double>(glyph.width));
        };
        for (Loop& loop : shape) {
            Loop out;
            for (Piece p : loop) {
                if (p.line) {
                    P a{p.x0, p.y0}, b{p.x3, p.y3};
                    auto cut = [&](P& q, P other) {   // q moved along the line towards `other` until it is between lo and hi
                        const double limit = q.y < lo ? lo : q.y > hi ? hi : q.y;
                        if (limit != q.y && std::abs(other.y - q.y) > 1e-9 && (other.y - limit) * (q.y - limit) < 0) {
                            q = q + (other - q) * ((limit - q.y) / (other.y - q.y));
                        }
                    };
                    const P a0 = a;
                    cut(a, b);
                    cut(b, a0);
                    clamp_point(a.x, a.y);
                    clamp_point(b.x, b.y);
                    if (!out.empty() && len(P{out.back().x3, out.back().y3} - a) > 1e-6) add_line(out, {out.back().x3, out.back().y3}, a);
                    add_line(out, a, b);
                    continue;
                }
                clamp_point(p.x0, p.y0), clamp_point(p.x1, p.y1), clamp_point(p.x2, p.y2), clamp_point(p.x3, p.y3);
                if (!out.empty() && len(P{out.back().x3, out.back().y3} - P{p.x0, p.y0}) > 1e-6) add_line(out, {out.back().x3, out.back().y3}, {p.x0, p.y0});
                out.push_back(p);
            }
            if (out.size() >= 2 && len(P{out.back().x3, out.back().y3} - P{out.front().x0, out.front().y0}) > 1e-6) {
                add_line(out, {out.back().x3, out.back().y3}, {out.front().x0, out.front().y0});
            }
            loop = std::move(out);
        }
    }
    return shape;
}

// The shape flattened: line segments
struct Seg {
    P a, b;
};

std::vector<Seg> flatten(const std::vector<Loop>& shape) {
    std::vector<Seg> out;
    for (const Loop& loop : shape) {
        for (const Piece& p : loop) {
            const P a{p.x0, p.y0}, c1{p.x1, p.y1}, c2{p.x2, p.y2}, b{p.x3, p.y3};
            if (p.line) {
                out.push_back({a, b});
                continue;
            }
            constexpr int kSteps = 12;
            P prev = a;
            for (int i = 1; i <= kSteps; ++i) {
                const double t = static_cast<double>(i) / kSteps, u = 1 - t;
                const P q = a * (u * u * u) + c1 * (3 * u * u * t) + c2 * (3 * u * t * t) + b * (t * t * t);
                out.push_back({prev, q});
                prev = q;
            }
        }
    }
    return out;
}

P nearest_on_segment(P p, P a, P b) {
    const P ab = b - a;
    const double l2 = dot(ab, ab);
    const double t = l2 > 0 ? std::clamp(dot(p - a, ab) / l2, 0.0, 1.0) : 0.0;
    return a + ab * t;
}

// The L-infinity distance from p to the segment ab (the largest of |dx|, |dy| to the nearest point): convex and piecewise linear along the
// segment, so its least is at an end or where |dx| = |dy| or one of them is 0
double square_distance_to_segment(P p, P a, P b) {
    const P u = b - a, q = a - p;
    auto at = [&](double t) { return std::max(std::abs(q.x + u.x * t), std::abs(q.y + u.y * t)); };
    double best = std::min(at(0), at(1));
    auto try_t = [&](double num, double den) {
        if (std::abs(den) < 1e-12) return;
        const double t = num / den;
        if (t > 0 && t < 1) best = std::min(best, at(t));
    };
    try_t(-q.x, u.x);
    try_t(-q.y, u.y);
    try_t(q.y - q.x, u.x - u.y);
    try_t(-(q.x + q.y), u.x + u.y);
    return best;
}

double square_distance(const std::vector<Seg>& segs, P p) {
    double best = 1e30;
    for (const Seg& s : segs) best = std::min(best, square_distance_to_segment(p, s.a, s.b));
    return best;
}

// Signed distance to the shape: positive inside (even-odd), glyph pixel units; `normal`, when given, the outward unit normal (towards the
// nearest point of the outline from inside)
// `near_segs`: the segments that can be the nearest (render's cull; all of them by default); the inside test always takes every segment
double signed_distance(const std::vector<Seg>& segs, P p, P* normal = nullptr, const std::vector<Seg>* near_segs = nullptr) {
    bool inside = false;
    double best = 1e30;
    P near{p};
    for (const Seg& s : segs) {
        if ((s.a.y > p.y) != (s.b.y > p.y)) {
            const double x = s.a.x + (p.y - s.a.y) / (s.b.y - s.a.y) * (s.b.x - s.a.x);
            if (x > p.x) inside = !inside;
        }
        if (near_segs != nullptr) continue;
        const P q = nearest_on_segment(p, s.a, s.b);
        const double d = len(q - p);
        if (d < best) best = d, near = q;
    }
    if (near_segs != nullptr) {
        for (const Seg& s : *near_segs) {
            const P q = nearest_on_segment(p, s.a, s.b);
            const double d = len(q - p);
            if (d < best) best = d, near = q;
        }
    }
    if (normal) *normal = best > 1e-9 ? (inside ? (near - p) : (p - near)) * (1 / best) : P{0, 0};
    return inside ? best : -best;
}

// The distance from p to the nearest segment (L2), and in `out` the segments within radius(that distance) of p
template <class Radius>
double segments_near(const std::vector<Seg>& segs, P p, Radius radius, std::vector<double>& scratch, std::vector<Seg>& out) {
    scratch.resize(segs.size());
    double best = 1e30;
    for (std::size_t i = 0; i < segs.size(); ++i) {
        scratch[i] = len(nearest_on_segment(p, segs[i].a, segs[i].b) - p);
        best = std::min(best, scratch[i]);
    }
    const double r = radius(best);
    out.clear();
    for (std::size_t i = 0; i < segs.size(); ++i) {
        if (scratch[i] <= r) out.push_back(segs[i]);
    }
    return best;
}

// The rim reaches p: p moved back by the rim's offset is within the rim's width of the body, with a square pen (L-infinity: the corners stay
// square, as the original's are)
bool in_rim(const std::vector<Seg>& segs, const font_style::Style& style, P p, const std::vector<Seg>* near_segs = nullptr) {
    const P q = p - P{style.rim_dx, style.rim_dy};
    if (style.glow) return signed_distance(segs, q, nullptr, near_segs) > -style.rim;   // a glow is round
    return signed_distance(segs, q, nullptr, near_segs) > 0 || square_distance(near_segs != nullptr ? *near_segs : segs, q) < style.rim;
}

// What the style draws at a point: the body (inside the shape) in the fill, the body moved by the rim's offset and grown by its width in the rim,
// both lit by the body's outward normal there; false outside both
// `near_body`, `near_rim` (render's cull): the segments that can be nearest to p and to p moved back by the rim's offset
// `segs` and `rim_segs` (when given) are the segments for the inside tests of p and of p moved back (all of them, or those spanning p's row)
bool colour_at(const std::vector<Seg>& segs, const vector_font::Glyph& glyph, const font_style::Style& style, P p, font_style::Rgb& out,
               const std::vector<Seg>* near_body = nullptr, const std::vector<Seg>* near_rim = nullptr, const std::vector<Seg>* rim_segs = nullptr) {
    const std::vector<Seg>& moved_segs = rim_segs != nullptr ? *rim_segs : segs;
    P n;
    const double d = signed_distance(segs, p, &n, near_body);
    if (d > 0) {
        out = style.glow ? font_style::depth_at(style, d) : font_style::fill_at(style, p.y, glyph.base, glyph.height, n.x, n.y);
        return true;
    }
    if (!in_rim(moved_segs, style, p, near_rim)) return false;
    out = style.glow ? font_style::glow_at(style, -signed_distance(moved_segs, p - P{style.rim_dx, style.rim_dy}, nullptr, near_rim))
                     : font_style::rim_at(style, n.x, n.y);
    return true;
}

double luminance(double r, double g, double b) { return 0.3 * r + 0.59 * g + 0.11 * b; }

}  // namespace

bool parse_hints(const std::string& text, Hints& hints, std::string& error) {
    std::istringstream lines(text);
    std::string line;
    int number = 0;
    auto vertex = [](const std::string& word, std::pair<int, int>& out) {
        const auto dot_at = word.find('.');
        if (dot_at == std::string::npos) return false;
        try {
            out = {std::stoi(word.substr(0, dot_at)), std::stoi(word.substr(dot_at + 1))};
        } catch (...) {
            return false;
        }
        return true;
    };
    while (std::getline(lines, line)) {
        ++number;
        if (const auto hash = line.find('#'); hash != std::string::npos) line.erase(hash);
        std::istringstream words(line);
        std::string head;
        if (!(words >> head)) continue;
        auto bad = [&](const std::string& why) {
            error = "line " + std::to_string(number) + ": " + why;
            return false;
        };
        if (head == "glyph") {
            int index = -1;
            if (!(words >> index) || index < 0) return bad("glyph without a number");
            std::string rest;
            std::getline(words, rest);
            const auto colon = rest.find(':');
            if (colon == std::string::npos) return bad("glyph without ':'");
            GlyphHints& gh = hints.glyphs[index];
            std::istringstream commands(rest.substr(colon + 1));
            std::string command;
            while (std::getline(commands, command, ';')) {
                std::istringstream cw(command);
                std::string verb;
                if (!(cw >> verb)) continue;
                if (verb == "exact") {
                    gh.exact = true;
                } else if (verb == "radius") {
                    if (!(cw >> gh.radius) || gh.radius <= 0) return bad("radius without a number");
                } else if (verb == "dent") {
                    std::string word;
                    std::pair<int, int> at;
                    double depth = 0;
                    if (!(cw >> word) || !vertex(word, at) || !(cw >> depth)) return bad("dent takes LOOP.PIECE DEPTH");
                    gh.dent.emplace_back(at, depth);
                } else if (verb == "grow") {
                    int l = -1;
                    double d = 0;
                    if (!(cw >> l >> d) || l < 0) return bad("grow takes LOOP AMOUNT");
                    gh.grow.emplace_back(l, d);
                } else if (verb == "tol") {
                    if (!(cw >> gh.tol)) return bad("tol without a number");
                } else if (verb == "straight") {
                    std::string w1, w2;
                    std::pair<int, int> from, to;
                    if (!(cw >> w1 >> w2) || !vertex(w1, from) || !vertex(w2, to)) return bad("straight takes LOOP.VERTEX LOOP.VERTEX");
                    gh.straight.emplace_back(from, to);
                } else if (verb == "draw") {
                    std::string op;
                    Loop loop;
                    P at{0, 0}, start{0, 0};
                    auto num = [&](double& v) { return static_cast<bool>(cw >> v); };
                    while (cw >> op) {
                        if (op == "M") {
                            if (!loop.empty()) return bad("draw: M before Z");
                            if (!num(at.x) || !num(at.y)) return bad("draw: M takes x y");
                            start = at;
                        } else if (op == "L" || op == "C") {
                            Piece p;
                            p.x0 = at.x, p.y0 = at.y;
                            if (op == "L") {
                                if (!num(p.x3) || !num(p.y3)) return bad("draw: L takes x y");
                                p.x1 = p.x0, p.y1 = p.y0, p.x2 = p.x3, p.y2 = p.y3;
                            } else {
                                if (!num(p.x1) || !num(p.y1) || !num(p.x2) || !num(p.y2) || !num(p.x3) || !num(p.y3)) return bad("draw: C takes six numbers");
                                p.line = false;
                            }
                            loop.push_back(p);
                            at = {p.x3, p.y3};
                        } else if (op == "Z") {
                            if (loop.empty()) return bad("draw: an empty outline");
                            if (at.x != start.x || at.y != start.y) {
                                Piece p;
                                p.x0 = p.x1 = at.x, p.y0 = p.y1 = at.y, p.x2 = p.x3 = start.x, p.y2 = p.y3 = start.y;
                                loop.push_back(p);
                            }
                            gh.drawn.push_back(std::move(loop));
                            loop.clear();
                            at = start;
                        } else {
                            return bad("draw: unknown " + op);
                        }
                    }
                    if (!loop.empty()) return bad("draw: an outline without Z");
                } else if (verb == "notches") {
                    gh.notches = true;
                } else if (verb == "round" || verb == "sharp" || verb == "smooth" || verb == "flat" || verb == "stem") {
                    auto& list = verb == "round" ? gh.round : verb == "sharp" ? gh.sharp : verb == "flat" ? gh.flat : verb == "stem" ? gh.stem : gh.smooth;
                    std::string word;
                    while (cw >> word) {
                        std::pair<int, int> at;
                        if (!vertex(word, at)) return bad(verb + " takes LOOP.VERTEX, not " + word);
                        list.push_back(at);
                    }
                } else {
                    return bad("unknown " + verb);
                }
            }
            continue;
        }
        if (head == "bowls") {
            if (!(words >> hints.bowls) || hints.bowls <= 0) return bad("bowls takes the longest cut, in pixels");
            continue;
        }
        if (head == "glow") {
            hints.glow = true;
            continue;
        }
        if (head == "core") {
            if (!(words >> hints.core) || hints.core < 1 || hints.core > 31) return bad("core takes a level, 1 to 31");
            continue;
        }
        if (head == "frame") {
            if (!(words >> hints.frame_cap >> hints.frame_pivot) || hints.frame_cap < 1) return bad("frame takes the row glyphs stand on and the lean's row");
            continue;
        }
        if (head == "italic") {
            hints.italic = true;
            continue;
        }
        if (head == "parallel") {
            if (!(words >> hints.parallel) || hints.parallel < 0) return bad("parallel takes the widest angle, in degrees");
            continue;
        }
        if (head == "flats") {
            if (!(words >> hints.flats) || hints.flats < 2) return bad("flats takes the shortest flat run, 2 pixels or more");
            continue;
        }
        if (head == "corners") {
            std::string kind;
            words >> kind;
            if (kind != "round" && kind != "sharp") return bad("corners takes round or sharp");
            hints.round_corners = kind == "round";
            continue;
        }
        double value = 0;
        if (!(words >> value)) return bad(head + " without a number");
        if (head == "tol") {
            hints.tol = value;
        } else if (head == "long") {
            hints.long_edge = value;
        } else if (head == "chamfer") {
            hints.chamfer = value;
        } else if (head == "straight") {
            hints.straight = value;
        } else if (head == "radius") {
            hints.radius = value;
        } else if (head == "slant") {
            hints.slant = value;
            hints.slant_given = true;
        } else {
            return bad("unknown " + head);
        }
    }
    return true;
}

const std::string& embedded_hints(const std::string& font) {
    // core/font_hints/<FONT>.txt, made into one table by cmake/opentony_font_hints.cmake
    static const std::map<std::string, std::string> table = {
#include "font_hints.inc"
    };
    static const std::string none;
    const auto it = table.find(font);
    return it == table.end() ? none : it->second;
}

std::vector<Loop> fit(const vector_font::Glyph& glyph, const font_style::Style& style, const Hints& hints, std::string* dump) {
    const GlyphHints& gh = hints_of(hints, glyph.index);
    if (!gh.drawn.empty()) {   // drawn upright in a capital's frame: leaned about the baseline (y 11 in INGAME1), moved to the glyph's rows
        const double down = glyph.base - hints.frame_cap;
        auto place = [&](double& x, double& y) {
            x += style.slant * (y - hints.frame_pivot);
            y += down;
        };
        std::vector<Loop> shape = gh.drawn;
        for (Loop& loop : shape) {
            for (Piece& p : loop) place(p.x0, p.y0), place(p.x1, p.y1), place(p.x2, p.y2), place(p.x3, p.y3);
        }
        return shape;
    }
    return fit_impl(glyph, style, hints, style.slant, true, dump, nullptr);
}

double measure_slant(const vector_font::Font& font, const font_style::Style& style, const Hints& hints) {
    // the font's numbers alone: a glyph's hints or `flats` (which pins the stems' feet) would move the font's slant with every hint
    Hints plain;
    plain.tol = hints.tol, plain.long_edge = hints.long_edge, plain.straight = hints.straight, plain.chamfer = hints.chamfer;
    std::vector<std::pair<double, double>> leans;
    for (const vector_font::Glyph& g : font.glyphs) {
        if (g.width > 0 && g.height > 0) fit_impl(g, style, plain, 0, false, nullptr, &leans);
    }
    if (leans.empty()) return 0;
    std::sort(leans.begin(), leans.end());
    double total = 0;
    for (const auto& l : leans) total += l.second;
    double run = 0;
    for (const auto& [lean, weight] : leans) {
        run += weight;
        if (run * 2 >= total) return lean;
    }
    return leans.back().first;
}

png::Image render(const std::vector<Loop>& shape, const vector_font::Glyph& glyph, const font_style::Style& style, int scale, int samples) {
    scale = std::max(1, scale);
    samples = std::max(1, samples);
    const int w = glyph.width * scale, h = glyph.height * scale;
    png::Image image(w, h);
    const std::vector<Seg> segs = flatten(shape);
    const double all = static_cast<double>(samples) * samples;
    const double grow = style.rim * std::sqrt(2.0) + std::hypot(style.rim_dx, style.rim_dy);   // how far past the body the rim can reach
    std::vector<Seg> near_body, near_rim, row_body, row_rim;
    std::vector<double> distances;
    // the segments spanning a y in the row's band (the inside test's only candidates), for the body and for the rim's offset
    auto spanning = [&segs](double y0, double y1, std::vector<Seg>& out) {
        out.clear();
        for (const Seg& s : segs) {
            if (std::max(s.a.y, s.b.y) >= y0 && std::min(s.a.y, s.b.y) <= y1) out.push_back(s);
        }
    };
    for (int oy = 0; oy < h; ++oy) {
        const double band0 = static_cast<double>(oy) / scale - 1e-9, band1 = static_cast<double>(oy + 1) / scale + 1e-9;
        spanning(band0, band1, row_body);
        spanning(band0 - style.rim_dy, band1 - style.rim_dy, row_rim);
        for (int ox = 0; ox < w; ++ox) {
            const P centre{(ox + 0.5) / scale, (oy + 0.5) / scale};
            const double half = 0.75 / scale;   // more than half a pixel's diagonal
            const double dc = signed_distance(row_body, centre, nullptr, &segs);   // the centre is in the row: its inside test needs only the row's
            if (dc < -grow - half) continue;
            // a sample is within `half` of the centre, so its nearest segment is within |dc| + 2 half of the centre (L2); for the rim's square pen
            // (L-infinity, at most L2 and at least L2 / sqrt 2) within sqrt 2 (|d| + half) + half of the offset centre. Same pixels, fewer segments
            const P moved = centre - P{style.rim_dx, style.rim_dy};
            segments_near(segs, centre, [&](double d) { return d + 2 * half; }, distances, near_body);
            segments_near(segs, moved, [&](double d) { return std::sqrt(2.0) * (d + half) + half; }, distances, near_rim);
            double r = 0, g = 0, b = 0;
            int hit = 0;
            for (int sy = 0; sy < samples; ++sy) {
                for (int sx = 0; sx < samples; ++sx) {
                    font_style::Rgb c;
                    if (!colour_at(row_body, glyph, style, P{(ox + (sx + 0.5) / samples) / scale, (oy + (sy + 0.5) / samples) / scale}, c,
                                   &near_body, &near_rim, &row_rim)) {
                        continue;
                    }
                    r += c.r, g += c.g, b += c.b;
                    ++hit;
                }
            }
            if (hit == 0) continue;
            std::uint8_t* px = image.rgba.data() + (static_cast<std::size_t>(oy) * static_cast<std::size_t>(w) + static_cast<std::size_t>(ox)) * 4;
            px[0] = static_cast<std::uint8_t>(std::lround(std::clamp(r / hit, 0.0, 255.0)));
            px[1] = static_cast<std::uint8_t>(std::lround(std::clamp(g / hit, 0.0, 255.0)));
            px[2] = static_cast<std::uint8_t>(std::lround(std::clamp(b / hit, 0.0, 255.0)));
            px[3] = static_cast<std::uint8_t>(std::lround(hit / all * 255));
        }
    }
    return image;
}

Faithful faithful(const std::vector<Loop>& shape, const vector_font::Glyph& glyph, const font_style::Style& style) {
    Faithful f;
    const png::Image one = render(shape, glyph, style, 1, 4);
    const std::vector<Seg> segs = flatten(shape);
    int both = 0, fill = 0, fill_ok = 0;
    double differ = 0;
    const double widen = 2.0 / 31 * 255;
    auto orig_at = [&](int x, int y) { return x >= 0 && y >= 0 && x < glyph.width && y < glyph.height && glyph.psx[static_cast<std::size_t>(y * glyph.width + x)] != 0; };
    auto drawn_at = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < glyph.width && y < glyph.height && one.rgba[static_cast<std::size_t>(y * glyph.width + x) * 4 + 3] > 127;
    };
    for (int y = 0; y < glyph.height; ++y) {
        for (int x = 0; x < glyph.width; ++x) {
            const std::size_t i = static_cast<std::size_t>(y * glyph.width + x);
            const bool orig = orig_at(x, y);
            const bool drawn = drawn_at(x, y);
            both += orig && drawn;
            if (orig != drawn) {
                // a half-pixel shift (the other picture has this value next door) counts half: straightening a stair flips half its pixels
                auto other = [&](int qx, int qy) { return orig ? drawn_at(qx, qy) : orig_at(qx, qy); };
                const bool shift = other(x - 1, y) || other(x + 1, y) || other(x, y - 1) || other(x, y + 1);
                differ += shift ? 0.5 : 1.0;
            }
            if (!orig || !drawn || font_style::is_rim(style, glyph.psx[i])) continue;
            double lo = 1e9, hi = -1e9;
            for (int ny = y - 1; ny <= y + 1; ++ny) {
                for (int nx = x - 1; nx <= x + 1; ++nx) {
                    if (nx < 0 || ny < 0 || nx >= glyph.width || ny >= glyph.height) continue;
                    const std::uint16_t c = glyph.psx[static_cast<std::size_t>(ny * glyph.width + nx)];
                    if (c == 0 || font_style::is_rim(style, c)) continue;
                    const std::uint32_t rgba = vector_font::psx_rgba(c);
                    const double l = luminance(rgba & 0xff, (rgba >> 8) & 0xff, (rgba >> 16) & 0xff);
                    lo = std::min(lo, l), hi = std::max(hi, l);
                }
            }
            font_style::Rgb c;
            if (!colour_at(segs, glyph, style, P{x + 0.5, y + 0.5}, c)) continue;
            const double l = luminance(c.r, c.g, c.b);
            ++fill;
            fill_ok += l >= lo - widen && l <= hi + widen;
        }
    }
    f.iou = both + differ > 0 ? both / (both + differ) : 1.0;
    f.colour = fill ? static_cast<double>(fill_ok) / fill : 1.0;
    return f;
}

namespace {

// The rim's width and offset that best cover the original's opaque pixels over the whole font (pixel centres against the opaque pixels: the
// fewest that differ), by turns from the measured runs: the runs are horizontal and vertical, the rim is drawn across the outline, so on a slanted
// stroke a run of 1 is about 0.7 drawn
void calibrate_rim(const vector_font::Font& font, Redraw& r) {
    std::vector<std::pair<const vector_font::Glyph*, std::vector<Seg>>> fitted;
    for (const vector_font::Glyph& g : font.glyphs) {
        if (g.width > 0 && g.height > 0 && !hints_of(r.hints, g.index).exact) fitted.emplace_back(&g, flatten(fit(g, r.style, r.hints)));
    }
    // A width or an offset is tried 151 times a font, so what does not change with it is worked out once: the pixels in the body, and for the width's
    // turn (the offset stands still) each pixel's distance. A try stops when it can no longer win.
    struct Dot {
        const std::vector<Seg>* segs;
        P p;
        bool opaque;
    };
    std::vector<Dot> dots;   // the pixels outside the body: only the rim can cover them
    int in_body = 0;         // body pixels the original leaves transparent: wrong whatever the rim
    for (const auto& [g, segs] : fitted) {
        for (int y = 0; y < g->height; ++y) {
            for (int x = 0; x < g->width; ++x) {
                const P p{x + 0.5, y + 0.5};
                const bool opaque = g->psx[static_cast<std::size_t>(y * g->width + x)] != 0;
                if (signed_distance(segs, p) > 0) {
                    in_body += !opaque;
                } else {
                    dots.push_back({&segs, p, opaque});
                }
            }
        }
    }
    // in_rim's answer without its distances: a segment whose box is out of reach is passed over, and one within reach settles it
    auto covers = [](const Dot& dot, const font_style::Style& st) {
        const P q = dot.p - P{st.rim_dx, st.rim_dy};
        bool inside = false;
        for (const Seg& s : *dot.segs) {
            if ((s.a.y > q.y) != (s.b.y > q.y)) {
                const double x = s.a.x + (q.y - s.a.y) / (s.b.y - s.a.y) * (s.b.x - s.a.x);
                if (x > q.x) inside = !inside;
            }
            if (std::min(s.a.x, s.b.x) - q.x >= st.rim || q.x - std::max(s.a.x, s.b.x) >= st.rim || std::min(s.a.y, s.b.y) - q.y >= st.rim ||
                q.y - std::max(s.a.y, s.b.y) >= st.rim) {
                continue;
            }
            if ((st.glow ? len(q - nearest_on_segment(q, s.a, s.b)) : square_distance_to_segment(q, s.a, s.b)) < st.rim) return true;
        }
        return inside;
    };
    auto misses = [&](const font_style::Style& st, int limit) {
        int wrong = in_body;
        for (const Dot& dot : dots) {
            if (wrong >= limit) break;
            wrong += covers(dot, st) != dot.opaque;
        }
        return wrong;
    };
    // The rim width past which in_rim covers the dot, at the style's offset
    auto reach = [](const Dot& dot, const font_style::Style& st) {
        const P q = dot.p - P{st.rim_dx, st.rim_dy};
        const double d = signed_distance(*dot.segs, q);
        if (st.glow) return -d;
        return d > 0 ? -1e30 : square_distance(*dot.segs, q);
    };
    font_style::Style st = r.style;
    int best = misses(st, std::numeric_limits<int>::max());
    std::vector<double> reaches(dots.size());
    for (int round = 0; round < 2; ++round) {
        for (double* value : {&st.rim, &st.rim_dx, &st.rim_dy}) {
            const double was = *value;
            double pick = was;
            if (value == &st.rim) std::transform(dots.begin(), dots.end(), reaches.begin(), [&](const Dot& dot) { return reach(dot, st); });
            for (int k = -12; k <= 12; ++k) {
                if (k == 0) continue;   // `was` itself: the best so far
                *value = was + k * 0.05;
                int m = in_body;
                if (value == &st.rim) {
                    if (*value < 0.3) continue;
                    for (std::size_t i = 0; i < dots.size(); ++i) m += (reaches[i] < *value) != dots[i].opaque;
                } else {
                    m = misses(st, best);
                }
                if (m < best) best = m, pick = *value;
            }
            *value = pick;
        }
    }
    r.style.rim = st.rim;
    r.style.rim_dx = st.rim_dx;
    r.style.rim_dy = st.rim_dy;
}

}  // namespace

Redraw prepare(const vector_font::Font& font, const std::string* hints) {
    Redraw r;
    const std::string& text = hints ? *hints : embedded_hints(font.name);
    if (text.empty()) return r;
    if (!parse_hints(text, r.hints, r.error)) {
        r.error = font.name + " hints: " + r.error;
        return r;
    }
    r.style = font_style::measure(font, r.hints.core, r.hints.core >= 0 ? r.hints.frame_cap : -1);
    r.style.glow = r.hints.glow;
    r.style.slant = r.hints.slant_given ? r.hints.slant : measure_slant(font, r.style, r.hints);
    r.ok = !r.style.stops.empty();
    if (r.ok) calibrate_rim(font, r);
    if (!r.ok) r.error = font.name + ": no fill colours to measure";
    return r;
}

bool draw(const Redraw& redraw, const vector_font::Glyph& glyph, int scale, png::Image& out, Faithful* measured) {
    if (!redraw.ok || glyph.width <= 0 || glyph.height <= 0) return false;
    if (hints_of(redraw.hints, glyph.index).exact) return false;
    const std::vector<Loop> shape = fit(glyph, redraw.style, redraw.hints);
    Faithful f = faithful(shape, glyph, redraw.style);
    f.drawn = !hints_of(redraw.hints, glyph.index).drawn.empty();
    if (measured) *measured = f;
    if (!f.pass()) return false;
    out = render(shape, glyph, redraw.style, scale, 4);
    return true;
}

}  // namespace thpsource2::font_redraw
