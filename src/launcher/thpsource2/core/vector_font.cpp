// THPSource2 launcher: the game's fonts as vector glyphs (vector_font.hpp)
#include "vector_font.hpp"

#include "font_redraw.hpp"
#include "medal_redraw.hpp"
#include "paused_redraw.hpp"

#include "hal/texture_key_hash.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <deque>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <system_error>
#include <thread>

namespace thpsource2::vector_font {

namespace {

constexpr std::uint32_t kFormatArgb1555 = 2;   // OT_HAL_PIXEL_ARGB1555 (src/hal/video.h)
constexpr double kMaxReach = 1.5;              // how far along an edge a corner's curve may start, in pixels

struct Point {
    double x = 0, y = 0;
};

// Directions of a pixel edge: +x, +y, -x, -y (y down). The outline keeps the inside on its right.
constexpr int kDx[4] = {1, 0, -1, 0};
constexpr int kDy[4] = {0, 1, 0, -1};

struct Corner {
    int x = 0, y = 0;
    int dir_in = 0, dir_out = 0;
    int len_in = 0, len_out = 0;
};

// The closed pixel-edge loops of a bitmap, as corners
std::vector<std::vector<Corner>> loops_of(int w, int h, const std::vector<std::uint8_t>& in) {
    auto inside = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && in[static_cast<std::size_t>(y * w + x)] != 0; };
    struct Edge {
        int x, y, dir;
        bool used;
    };
    std::vector<Edge> edges;
    std::map<std::pair<int, int>, std::vector<int>> from;   // start vertex -> edges
    auto add = [&](int x, int y, int dir) {
        from[{x, y}].push_back(static_cast<int>(edges.size()));
        edges.push_back({x, y, dir, false});
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (!inside(x, y)) {
                continue;
            }
            if (!inside(x, y - 1)) add(x, y, 0);
            if (!inside(x + 1, y)) add(x + 1, y, 1);
            if (!inside(x, y + 1)) add(x + 1, y + 1, 2);
            if (!inside(x - 1, y)) add(x, y + 1, 3);
        }
    }
    std::vector<std::vector<Corner>> loops;
    for (std::size_t first = 0; first < edges.size(); ++first) {
        if (edges[first].used) {
            continue;
        }
        std::vector<int> dirs;   // one per unit edge, in order
        std::vector<std::pair<int, int>> starts;
        int e = static_cast<int>(first);
        while (e >= 0 && !edges[static_cast<std::size_t>(e)].used) {
            Edge& edge = edges[static_cast<std::size_t>(e)];
            edge.used = true;
            dirs.push_back(edge.dir);
            starts.emplace_back(edge.x, edge.y);
            const int nx = edge.x + kDx[edge.dir], ny = edge.y + kDy[edge.dir];
            int next = -1;
            // at a vertex two diagonal pixels share, take the right turn first, then straight on, then left
            for (int turn : {1, 0, 3}) {
                for (int candidate : from[{nx, ny}]) {
                    const Edge& c = edges[static_cast<std::size_t>(candidate)];
                    if (!c.used && c.dir == (edge.dir + turn) % 4) {
                        next = candidate;
                        break;
                    }
                }
                if (next >= 0) break;
            }
            e = next;
        }
        // corners: where the direction changes
        const int n = static_cast<int>(dirs.size());
        std::vector<int> at;
        for (int i = 0; i < n; ++i) {
            if (dirs[static_cast<std::size_t>(i)] != dirs[static_cast<std::size_t>((i + n - 1) % n)]) {
                at.push_back(i);
            }
        }
        std::vector<Corner> loop;
        const int m = static_cast<int>(at.size());
        for (int k = 0; k < m; ++k) {
            const int i = at[static_cast<std::size_t>(k)];
            const int prev = at[static_cast<std::size_t>((k + m - 1) % m)];
            const int next = at[static_cast<std::size_t>((k + 1) % m)];
            Corner c;
            c.x = starts[static_cast<std::size_t>(i)].first;
            c.y = starts[static_cast<std::size_t>(i)].second;
            c.dir_in = dirs[static_cast<std::size_t>((i + n - 1) % n)];
            c.dir_out = dirs[static_cast<std::size_t>(i)];
            c.len_in = (i - prev + n) % n;
            c.len_out = (next - i + n) % n;
            if (m == 1) {   // cannot happen for a closed pixel outline; kept total
                c.len_in = c.len_out = n;
            }
            loop.push_back(c);
        }
        loops.push_back(std::move(loop));
    }
    return loops;
}

void add_line(std::vector<Segment>& out, Point a, Point b) {
    if (a.x == b.x && a.y == b.y) {
        return;
    }
    Segment s;
    s.x0 = a.x;
    s.y0 = a.y;
    s.x1 = b.x;
    s.y1 = b.y;
    out.push_back(s);
}

// A quadratic added in y-monotone pieces (split at its turning point in y)
void add_quad(std::vector<Segment>& out, Point a, Point c, Point b) {
    const double den = a.y - 2 * c.y + b.y;
    const double t = den != 0 ? (a.y - c.y) / den : -1;
    if (t > 1e-6 && t < 1 - 1e-6) {
        const Point ac{a.x + (c.x - a.x) * t, a.y + (c.y - a.y) * t}, cb{c.x + (b.x - c.x) * t, c.y + (b.y - c.y) * t};
        const Point m{ac.x + (cb.x - ac.x) * t, ac.y + (cb.y - ac.y) * t};
        add_quad(out, a, ac, m);
        add_quad(out, m, cb, b);
        return;
    }
    if (a.y == b.y) {   // flat (or a sliver): no crossing either way
        return;
    }
    Segment s;
    s.x0 = a.x;
    s.y0 = a.y;
    s.cx = c.x;
    s.cy = c.y;
    s.x1 = b.x;
    s.y1 = b.y;
    s.quad = true;
    out.push_back(s);
}

// A layer's outline: every corner a curve where allowed and kept, else the stair; `curves` false gives the pixel-edge outline itself
std::vector<Segment> outline_of(int w, int h, const std::vector<std::uint8_t>& in, bool curves, int& curved, int& stairs) {
    std::vector<Segment> out;
    for (const auto& loop : loops_of(w, h, in)) {
        const std::size_t m = loop.size();
        std::vector<Point> entry(m), exit(m);
        std::vector<bool> quad(m, false);
        for (std::size_t k = 0; k < m; ++k) {
            const Corner& c = loop[k];
            const Point p{static_cast<double>(c.x), static_cast<double>(c.y)};
            entry[k] = exit[k] = p;
            if (!curves || (c.len_in >= 2 && c.len_out >= 2)) {
                continue;
            }
            const std::array<std::pair<double, double>, 2> reaches = {
                std::pair{std::min(c.len_in / 2.0, kMaxReach), std::min(c.len_out / 2.0, kMaxReach)}, std::pair{0.5, 0.5}};
            for (const auto& [rin, rout] : reaches) {
                const Point a{p.x - kDx[c.dir_in] * rin, p.y - kDy[c.dir_in] * rin};
                const Point b{p.x + kDx[c.dir_out] * rout, p.y + kDy[c.dir_out] * rout};
                if (curve_keeps_pixels(a.x, a.y, p.x, p.y, b.x, b.y)) {
                    entry[k] = a;
                    exit[k] = b;
                    quad[k] = true;
                    break;
                }
            }
            if (quad[k]) {
                ++curved;
            } else {
                ++stairs;
            }
        }
        for (std::size_t k = 0; k < m; ++k) {
            if (quad[k]) {
                Segment s;
                s.x0 = entry[k].x;
                s.y0 = entry[k].y;
                s.cx = loop[k].x;
                s.cy = loop[k].y;
                s.x1 = exit[k].x;
                s.y1 = exit[k].y;
                s.quad = true;   // one leg is horizontal, so it is monotone in y
                out.push_back(s);
            }
            add_line(out, exit[k], entry[(k + 1) % m]);
        }
    }
    return out;
}

// Where the segment crosses the horizontal line at y (half-open in y, so a vertex is counted once); false when it does not
bool crossing(const Segment& s, double y, double& x, int& dir) {
    const double lo = std::min(s.y0, s.y1), hi = std::max(s.y0, s.y1);
    if (s.y0 == s.y1 || y < lo || y >= hi) {
        return false;
    }
    dir = s.y1 > s.y0 ? 1 : -1;
    if (!s.quad) {
        x = s.x0 + (s.x1 - s.x0) * (y - s.y0) / (s.y1 - s.y0);
        return true;
    }
    const double a = s.y0 - 2 * s.cy + s.y1, b = 2 * (s.cy - s.y0), c = s.y0 - y;
    double t = 0;
    if (std::abs(a) < 1e-12) {
        t = -c / b;
    } else {
        const double root = std::sqrt(std::max(0.0, b * b - 4 * a * c));
        const double q = -0.5 * (b + (b >= 0 ? root : -root));
        const double t1 = q / a, t2 = q != 0 ? c / q : t1;
        t = (t1 >= -1e-9 && t1 <= 1 + 1e-9) ? t1 : t2;
    }
    t = std::clamp(t, 0.0, 1.0);
    const double u = 1 - t;
    x = u * u * s.x0 + 2 * u * t * s.cx + t * t * s.x1;
    return true;
}

// How many of the samples x samples points of each output pixel the outline holds (nonzero winding)
std::vector<std::uint16_t> coverage(const std::vector<Segment>& outline, int out_w, int out_h, int scale, int samples) {
    std::vector<std::uint16_t> count(static_cast<std::size_t>(out_w) * static_cast<std::size_t>(out_h), 0);
    std::vector<std::pair<double, int>> hits;
    for (int oy = 0; oy < out_h; ++oy) {
        for (int j = 0; j < samples; ++j) {
            const double y = (oy + (j + 0.5) / samples) / scale;
            hits.clear();
            for (const Segment& s : outline) {
                double x = 0;
                int dir = 0;
                if (crossing(s, y, x, dir)) {
                    hits.emplace_back(x, dir);
                }
            }
            std::sort(hits.begin(), hits.end());
            // sample g of the row (g = ox * samples + i) sits at x = (g + 0.5) / k; it counts when the crossings left of it (x > hit) wind nonzero, so a
            // span (a, b] of nonzero winding holds the samples floor(a k - 0.5) + 1 .. floor(b k - 0.5)
            const double k = static_cast<double>(samples) * scale;
            const long long last = static_cast<long long>(out_w) * samples - 1;
            std::uint16_t* row = count.data() + static_cast<std::size_t>(oy) * static_cast<std::size_t>(out_w);
            int winding = 0;
            for (std::size_t h = 0; h + 1 < hits.size(); ++h) {
                winding += hits[h].second;
                if (winding == 0) continue;
                const long long g0 = std::max(0LL, static_cast<long long>(std::floor(hits[h].first * k - 0.5)) + 1);
                const long long g1 = std::min(last, static_cast<long long>(std::floor(hits[h + 1].first * k - 0.5)));
                for (long long g = g0; g <= g1;) {
                    const long long px = g / samples, end = std::min(g1, px * samples + samples - 1);
                    row[px] = static_cast<std::uint16_t>(row[px] + (end - g + 1));
                    g = end + 1;
                }
            }
        }
    }
    return count;
}

bool holds(const std::vector<Segment>& outline, double px, double py) {
    int winding = 0;
    for (const Segment& s : outline) {
        double x = 0;
        int dir = 0;
        if (crossing(s, py, x, dir) && x < px) {
            winding += dir;
        }
    }
    return winding != 0;
}

std::uint16_t read16(const std::vector<std::uint8_t>& b, std::size_t at) {
    return static_cast<std::uint16_t>(b[at] | (b[at + 1] << 8));
}

std::uint32_t read32(const std::vector<std::uint8_t>& b, std::size_t at) {
    return static_cast<std::uint32_t>(b[at]) | (static_cast<std::uint32_t>(b[at + 1]) << 8) | (static_cast<std::uint32_t>(b[at + 2]) << 16) |
           (static_cast<std::uint32_t>(b[at + 3]) << 24);
}

int pow2(int n) {
    int p = 1;
    while (p < n) p *= 2;
    return p;
}

}  // namespace

const std::vector<std::string>& traced_fonts() {
    static const std::vector<std::string> names = {"S2FONT2", "MAINF", "S2FONT1", "S2TRICKS", "S2MENU1", "INGAME1", "S2FONT3",
                                                   "LTISYMBOL", "S2BIO", "S2GOAL", "S2PARK1", "S2SKATA1", "TIME", "SCORE"};
    return names;
}

std::uint32_t psx_rgba(std::uint16_t psx) {
    if (psx == 0) {
        return 0;
    }
    auto eight = [](unsigned five) { return (five << 3) | (five >> 2); };
    const unsigned r = eight(psx & 31u), g = eight((psx >> 5) & 31u), b = eight((psx >> 10) & 31u);
    return r | (g << 8) | (b << 16) | 0xff000000u;
}

std::vector<std::vector<std::pair<int, int>>> pixel_loops(int width, int height, const std::vector<std::uint8_t>& mask) {
    std::vector<std::vector<std::pair<int, int>>> out;
    if (width <= 0 || height <= 0 || mask.size() != static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) return out;
    for (const auto& loop : loops_of(width, height, mask)) {
        std::vector<std::pair<int, int>> corners;
        for (const Corner& c : loop) corners.emplace_back(c.x, c.y);
        out.push_back(std::move(corners));
    }
    return out;
}

bool curve_keeps_pixels(double ax, double ay, double cx, double cy, double bx, double by) {
    // Loop-Blinn: with barycentric (b0, b1, b2) over (a, corner, b), u = b1 / 2 + b2 and v = b2; u^2 - v >= 0 is the corner's side of the curve. A pixel
    // centre inside the triangle on that side changes side when the corner becomes the curve.
    const double det = (cx - ax) * (by - ay) - (bx - ax) * (cy - ay);
    if (std::abs(det) < 1e-12) {
        return true;
    }
    const int x0 = static_cast<int>(std::floor(std::min({ax, bx, cx}))) - 1, x1 = static_cast<int>(std::ceil(std::max({ax, bx, cx}))) + 1;
    const int y0 = static_cast<int>(std::floor(std::min({ay, by, cy}))) - 1, y1 = static_cast<int>(std::ceil(std::max({ay, by, cy}))) + 1;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const double px = x + 0.5, py = y + 0.5;
            const double b1 = ((px - ax) * (by - ay) - (bx - ax) * (py - ay)) / det;
            const double b2 = ((cx - ax) * (py - ay) - (px - ax) * (cy - ay)) / det;
            const double b0 = 1 - b1 - b2;
            if (b0 <= 1e-9 || b1 <= 1e-9 || b2 <= 1e-9) {
                continue;
            }
            const double u = b1 / 2 + b2, v = b2;
            if (u * u - v >= -1e-9) {
                return false;
            }
        }
    }
    return true;
}

Glyph trace(int width, int height, const std::vector<std::uint16_t>& psx) {
    Glyph g;
    g.width = width;
    g.height = height;
    g.psx = psx;
    const std::size_t n = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (n == 0 || psx.size() != n) {
        return g;
    }
    // Each colour's mean 4-way distance to the nearest transparent pixel (outside the picture counts as transparent): outer colours first
    std::vector<int> dist(n, -1);
    std::deque<int> queue;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const int i = y * width + x;
            if (psx[static_cast<std::size_t>(i)] == 0) {
                dist[static_cast<std::size_t>(i)] = 0;
                queue.push_back(i);
            } else if (x == 0 || y == 0 || x == width - 1 || y == height - 1) {
                dist[static_cast<std::size_t>(i)] = 1;
                queue.push_back(i);
            }
        }
    }
    while (!queue.empty()) {
        const int i = queue.front();
        queue.pop_front();
        const int x = i % width, y = i / width;
        for (int d = 0; d < 4; ++d) {
            const int nx = x + kDx[d], ny = y + kDy[d];
            if (nx < 0 || ny < 0 || nx >= width || ny >= height) continue;
            const std::size_t j = static_cast<std::size_t>(ny * width + nx);
            if (dist[j] < 0) {
                dist[j] = dist[static_cast<std::size_t>(i)] + 1;
                queue.push_back(static_cast<int>(j));
            }
        }
    }
    std::vector<std::uint16_t> colours;
    std::map<std::uint16_t, std::pair<long, long>> sum;   // colour -> (distance total, pixels)
    for (std::size_t i = 0; i < n; ++i) {
        if (psx[i] == 0) continue;
        if (!sum.count(psx[i])) colours.push_back(psx[i]);
        sum[psx[i]].first += dist[i];
        sum[psx[i]].second += 1;
    }
    std::stable_sort(colours.begin(), colours.end(), [&](std::uint16_t a, std::uint16_t b) {
        return sum[a].first * sum[b].second < sum[b].first * sum[a].second;
    });
    std::map<std::uint16_t, std::size_t> order;
    for (std::size_t k = 0; k < colours.size(); ++k) order[colours[k]] = k;

    for (std::size_t k = 0; k < colours.size(); ++k) {
        std::vector<std::uint8_t> in(n, 0);
        for (std::size_t i = 0; i < n; ++i) {
            in[i] = psx[i] != 0 && order[psx[i]] >= k ? 1 : 0;
        }
        Layer layer;
        layer.psx = colours[k];
        layer.rgba = psx_rgba(colours[k]);
        int curved = 0, stairs = 0;
        layer.outline = outline_of(width, height, in, true, curved, stairs);
        // the per-corner check sees one corner; a curve can still reach into another loop's pixels: then this layer is all stairs
        const auto cover = coverage(layer.outline, width, height, 1, 1);
        bool same = true;
        for (std::size_t i = 0; i < n && same; ++i) same = (cover[i] != 0) == (in[i] != 0);
        if (!same) {
            int unused = 0;
            layer.outline = outline_of(width, height, in, false, unused, unused);
            g.stair_fallback = true;
            stairs += curved;
            curved = 0;
        }
        g.curves += curved;
        g.stairs += stairs;
        g.layers.push_back(std::move(layer));
    }

    // row bands
    g.row_band.assign(static_cast<std::size_t>(height), 0);
    std::vector<std::uint16_t> bands;
    bool mixed = false;
    for (int y = 0; y < height; ++y) {
        std::uint16_t band = 0;
        for (int x = 0; x < width; ++x) {
            const std::uint16_t c = psx[static_cast<std::size_t>(y * width + x)];
            if (c == 0 || c == colours.front()) continue;
            if (band == 0) {
                band = c;
            } else if (band != c) {
                band = 0xffff;
            }
        }
        g.row_band[static_cast<std::size_t>(y)] = band;
        if (band == 0xffff) mixed = true;
        if (band != 0 && band != 0xffff && std::find(bands.begin(), bands.end(), band) == bands.end()) bands.push_back(band);
    }
    g.banded = !mixed && bands.size() >= 2;
    return g;
}

bool parse(const std::vector<std::uint8_t>& fnt, const std::string& name, Font& font, std::string& error) {
    font = Font{};
    font.name = name;
    if (fnt.size() < 4) {
        error = name + ": short file";
        return false;
    }
    const std::uint32_t count = read32(fnt, 0);
    const std::size_t palette = 4 + static_cast<std::size_t>(count) * 16;
    if (count > 4096 || fnt.size() < palette + 32) {
        error = name + ": bad glyph count";
        return false;
    }
    std::array<std::uint16_t, 16> pal{};
    for (std::size_t i = 0; i < 16; ++i) pal[i] = read16(fnt, palette + i * 2);
    std::size_t cursor = palette + 32;
    for (std::uint32_t index = 0; index < count; ++index) {
        const std::size_t rec = 4 + static_cast<std::size_t>(index) * 16;
        const std::uint32_t stride = read32(fnt, rec);
        const int rows = static_cast<int>(read32(fnt, rec + 4) & 0xff);
        const int width = static_cast<int>(std::min<std::uint32_t>(read32(fnt, rec + 12) & 0xff, stride * 4));
        const std::size_t units = static_cast<std::size_t>(rows) * stride;
        const std::size_t size = units * 2 + ((units & 1) ? 2 : 0);
        if (stride > 1024 || cursor + size > fnt.size()) {
            error = name + ": glyph " + std::to_string(index) + " runs past the end";
            return false;
        }
        std::vector<std::uint16_t> pixels(static_cast<std::size_t>(width) * static_cast<std::size_t>(rows));
        const int tw = pow2(width), th = pow2(rows);
        std::vector<std::uint8_t> texels(static_cast<std::size_t>(tw) * static_cast<std::size_t>(th) * 2, 0);
        for (int y = 0; y < rows; ++y) {
            for (int x = 0; x < width; ++x) {
                const std::uint8_t byte = fnt[cursor + static_cast<std::size_t>(y) * stride * 2 + static_cast<std::size_t>(x / 2)];
                const std::uint16_t c = pal[(x & 1) ? (byte >> 4) : (byte & 15)];   // 0x8000 (STP, black) is opaque
                pixels[static_cast<std::size_t>(y * width + x)] = c;
                // the game's upload: 0 stays transparent, any other colour 0x8000 | r << 10 | g << 5 | b (plan F1 Standing facts)
                const std::uint16_t t = c == 0 ? 0 : static_cast<std::uint16_t>(0x8000 | ((c & 31) << 10) | (c & 0x3e0) | ((c >> 10) & 31));
                const std::size_t at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(tw) + static_cast<std::size_t>(x)) * 2;
                texels[at] = static_cast<std::uint8_t>(t & 0xff);
                texels[at + 1] = static_cast<std::uint8_t>(t >> 8);
            }
        }
        cursor += size;
        Glyph g = trace(width, rows, pixels);
        g.index = static_cast<int>(index);
        g.base = static_cast<int>(read32(fnt, rec + 8) & 0xff);
        g.key = ot_hal_texture_key(tw, th, kFormatArgb1555, texels.data(), texels.size());
        font.glyphs.push_back(std::move(g));
    }
    // F8: the PC font files end at index 58, but OpenTony's own Arcade and THPS1
    // screens use five additional punctuation glyphs.  Add them as synthetic
    // 4-bit glyphs with the font's own palette, so the character table and the
    // texture pack use the same 64-entry glyph set even with vector fonts off.
    struct Missing {
        int index;
        int width;
        int height;
    };
    if (count >= 59) {
        std::vector<std::uint32_t> existing;
        for (const Glyph& glyph : font.glyphs) existing.push_back(static_cast<std::uint32_t>(glyph.index));
        for (const Missing missing : {Missing{48, 10, 12}, Missing{59, 10, 12}, Missing{60, 10, 12},
                                      Missing{61, 12, 12}, Missing{62, 12, 12}, Missing{63, 4, 12}}) {
            if (std::find(existing.begin(), existing.end(), static_cast<std::uint32_t>(missing.index)) != existing.end()) continue;
        std::vector<std::uint16_t> pixels(static_cast<std::size_t>(missing.width) * missing.height, 0);
        auto dot = [&](int x, int y) {
            if (x >= 0 && x < missing.width && y >= 0 && y < missing.height) {
                pixels[static_cast<std::size_t>(y * missing.width + x)] = pal[1];
            }
        };
        if (missing.index == 48) {
            for (int x = 0; x < missing.width; ++x) {
                dot(x, missing.height - 2);
                dot(x, missing.height - 1);
            }
        } else if (missing.index == 59) {
            for (int y = 0; y < missing.height; ++y) {
                int x = 4 - y / 4;
                dot(std::max(1, x), y);
                dot(std::max(2, x) - 1, y);
            }
        } else if (missing.index == 60) {
            for (int y = 0; y < missing.height; ++y) {
                int x = 5 + y / 4;
                dot(std::min(missing.width - 2, x), y);
                dot(std::min(missing.width - 1, x + 1), y);
            }
        } else if (missing.index == 61) {
            for (int y = 0; y < missing.height; ++y) {
                int arm = std::min(missing.width - 2, std::abs(y - missing.height / 2) + 1);
                dot(arm, y);
                dot(arm + 1, y);
            }
        } else if (missing.index == 62) {
            for (int y = 0; y < missing.height; ++y) {
                int arm = std::min(missing.width - 2, std::abs(y - missing.height / 2) + 1);
                dot(missing.width - arm - 1, y);
                dot(missing.width - arm - 2, y);
            }
        } else {
            dot(1, 0);
            dot(2, 0);
            dot(2, 1);
            dot(1, 2);
        }
        const int tw = pow2(missing.width), th = pow2(missing.height);
        std::vector<std::uint8_t> texels(static_cast<std::size_t>(tw) * th * 2, 0);
        for (int y = 0; y < missing.height; ++y) {
            for (int x = 0; x < missing.width; ++x) {
                const std::uint16_t c = pixels[static_cast<std::size_t>(y * missing.width + x)];
                const std::uint16_t t = c == 0 ? 0 : static_cast<std::uint16_t>(0x8000 | ((c & 31) << 10) | (c & 0x3e0) | ((c >> 10) & 31));
                const std::size_t at = (static_cast<std::size_t>(y) * tw + x) * 2;
                texels[at] = static_cast<std::uint8_t>(t & 0xff);
                texels[at + 1] = static_cast<std::uint8_t>(t >> 8);
            }
        }
        Glyph g = trace(missing.width, missing.height, pixels);
        g.index = missing.index;
        g.base = missing.index == 63 ? 1 : missing.height;
        g.key = ot_hal_texture_key(tw, th, kFormatArgb1555, texels.data(), texels.size());
        font.glyphs.push_back(std::move(g));
        }
    }
    return true;
}

std::uint16_t colour_at(const Glyph& glyph, double x, double y) {
    std::uint16_t c = 0;
    for (const Layer& layer : glyph.layers) {
        if (holds(layer.outline, x, y)) c = layer.psx;
    }
    return c;
}

bool exact(const Glyph& glyph, std::string* why) {
    for (int y = 0; y < glyph.height; ++y) {
        for (int x = 0; x < glyph.width; ++x) {
            const std::uint16_t want = glyph.psx[static_cast<std::size_t>(y * glyph.width + x)];
            const std::uint16_t got = colour_at(glyph, x + 0.5, y + 0.5);
            if (want != got) {
                if (why) {
                    char text[96];
                    std::snprintf(text, sizeof text, "pixel (%d, %d): 0x%04x, the vectors give 0x%04x", x, y, want, got);
                    *why = text;
                }
                return false;
            }
        }
    }
    return true;
}

png::Image rasterise(const Glyph& glyph, int scale, int samples) {
    scale = std::max(1, scale);
    samples = std::max(1, samples);
    const int w = glyph.width * scale, h = glyph.height * scale;
    png::Image image(w, h);
    const std::size_t n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    std::vector<std::array<double, 4>> acc(n, {0, 0, 0, 0});   // premultiplied
    const double all = static_cast<double>(samples) * samples;
    for (const Layer& layer : glyph.layers) {
        const auto cover = coverage(layer.outline, w, h, scale, samples);
        const double r = (layer.rgba & 0xff) / 255.0, g = ((layer.rgba >> 8) & 0xff) / 255.0, b = ((layer.rgba >> 16) & 0xff) / 255.0;
        for (std::size_t i = 0; i < n; ++i) {
            const double a = cover[i] / all;
            if (a <= 0) continue;
            auto& d = acc[i];
            d[0] = r * a + d[0] * (1 - a);
            d[1] = g * a + d[1] * (1 - a);
            d[2] = b * a + d[2] * (1 - a);
            d[3] = a + d[3] * (1 - a);
        }
    }
    for (std::size_t i = 0; i < n; ++i) {
        const auto& d = acc[i];
        std::uint8_t* px = image.rgba.data() + i * 4;
        if (d[3] <= 0) continue;
        for (int c = 0; c < 3; ++c) px[c] = static_cast<std::uint8_t>(std::lround(std::clamp(d[c] / d[3], 0.0, 1.0) * 255));
        px[3] = static_cast<std::uint8_t>(std::lround(std::clamp(d[3], 0.0, 1.0) * 255));
    }
    return image;
}

int scale_for_lines(int lines) {
    if (lines <= 0) lines = 1080;
    return std::clamp((lines + 239) / 240, kMinScale, kMaxScale);
}

namespace {

namespace fs = std::filesystem;

bool read_bytes(const fs::path& path, std::vector<std::uint8_t>& bytes) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

std::string upper(std::string name) {
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return name;
}

// A .PRE: u32 count, then per file a NUL-ended name, padding to 4, u32 size, the bytes, padding to 4 (tony/assets.py PreArchive). Calls `take` for
// each file; false when the pack is cut short
template <class Take>
bool pre_files(const std::vector<std::uint8_t>& b, Take take) {
    if (b.size() < 4) return false;
    const std::uint32_t count = read32(b, 0);
    std::size_t at = 4;
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::size_t name_at = at;
        while (at < b.size() && b[at] != 0) ++at;
        if (at >= b.size()) return false;
        const std::string name(b.begin() + static_cast<std::ptrdiff_t>(name_at), b.begin() + static_cast<std::ptrdiff_t>(at));
        at = (at + 1 + 3) & ~std::size_t{3};
        if (at + 4 > b.size()) return false;
        const std::uint32_t size = read32(b, at);
        at += 4;
        if (size > b.size() - at) return false;
        take(name, b.begin() + static_cast<std::ptrdiff_t>(at), b.begin() + static_cast<std::ptrdiff_t>(at + size));
        at = (at + size + 3) & ~std::size_t{3};
    }
    return true;
}

struct FontFile {
    std::string name;   // NAME of traced_fonts()
    std::string from;   // the file it came from (a .FNT, or PACK.PRE:name.fnt)
    std::vector<std::uint8_t> bytes;
};

// The traced fonts in `dir`, whatever the files' case: each <NAME>.FNT, then each different copy of one inside a .PRE (packs in name order, so the
// list and its hash do not depend on the directory's order). A copy equal to one already listed is left out. False: a file would not read
bool font_files(const fs::path& dir, std::vector<FontFile>& out) {
    std::map<std::string, fs::path> fnt, pre;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = upper(it->path().filename().string());
        if (name.size() <= 4) continue;
        const std::string ext = name.substr(name.size() - 4);
        if (ext == ".FNT") fnt[name.substr(0, name.size() - 4)] = it->path();
        if (ext == ".PRE") pre[name] = it->path();
    }
    const std::vector<std::string>& traced = traced_fonts();
    bool ok = true;
    for (const std::string& name : traced) {
        auto it = fnt.find(name);
        if (it == fnt.end()) continue;
        FontFile file{name, it->second.filename().string(), {}};
        if (!read_bytes(it->second, file.bytes)) ok = false;
        out.push_back(std::move(file));
    }
    for (const auto& [pack, path] : pre) {
        std::vector<std::uint8_t> bytes;
        if (!read_bytes(path, bytes)) {
            ok = false;
            continue;
        }
        pre_files(bytes, [&](const std::string& entry, auto first, auto last) {
            const std::string name = upper(entry);
            if (name.size() <= 4 || name.compare(name.size() - 4, 4, ".FNT") != 0) return;
            const std::string font = name.substr(0, name.size() - 4);
            if (std::find(traced.begin(), traced.end(), font) == traced.end()) return;
            std::vector<std::uint8_t> copy(first, last);
            for (const FontFile& had : out) {
                if (had.name == font && had.bytes == copy) return;
            }
            out.push_back(FontFile{font, pack + ":" + entry, std::move(copy)});
        });
    }
    return ok;
}

// FNV-1a over the fonts' names and bytes: a new import with other files makes the set again
std::string fonts_hash(const fs::path& dir) {
    std::uint64_t h = 0xcbf29ce484222325ull;
    auto mix = [&h](std::uint8_t b) { h = (h ^ b) * 0x100000001b3ull; };
    std::vector<FontFile> files;
    if (!font_files(dir, files)) return {};
    for (const FontFile& file : files) {
        for (char c : file.name) mix(static_cast<std::uint8_t>(c));
        for (std::uint8_t b : file.bytes) mix(b);
    }
    char text[17];
    std::snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(h));
    return text;
}

}  // namespace

Result build(const fs::path& fnt_dir, const fs::path& out, int scale, Progress* progress) {
    Result result;
    scale = std::clamp(scale, kMinScale, kMaxScale);
    std::error_code ec;
    fs::remove_all(out, ec);
    fs::create_directories(out, ec);
    auto fail = [&result](const std::string& why) {
        ++result.failed;
        if (result.error.empty()) result.error = why;
    };
    std::vector<Font> fonts;
    std::vector<bool> copies;   // per font: a copy out of a .PRE
    std::vector<FontFile> files;
    if (!font_files(fnt_dir, files)) fail("a font file in " + fnt_dir.string() + " would not read");
    for (const FontFile& file : files) {
        Font font;
        std::string error;
        if (!parse(file.bytes, file.name, font, error)) {
            fail(file.from + ": " + (error.empty() ? "unreadable" : error));
            continue;
        }
        ++result.fonts;
        fonts.push_back(std::move(font));
        copies.push_back(file.from.find(':') != std::string::npos);
    }
    // a font with hints is redrawn (its style measured once here); the rest keep their original look
    // a font's style takes seconds to measure (the rim's calibration): every font on its own thread
    std::vector<font_redraw::Redraw> redraws(fonts.size());
    {
        std::vector<std::thread> measuring;
        for (std::size_t f = 0; f < fonts.size(); ++f) {
            measuring.emplace_back([&redraws, &fonts, f] { redraws[f] = font_redraw::prepare(fonts[f]); });
        }
        for (std::thread& t : measuring) t.join();
    }
    for (std::size_t f = 0; f < fonts.size(); ++f) {
        // a pack's copy whose colours the style cannot measure keeps its original look (the menus' S2FONT1..3); the loose file's must measure
        if (!redraws[f].error.empty() && !copies[f]) fail(redraws[f].error);
    }
    std::vector<std::pair<std::size_t, const Glyph*>> work;
    std::vector<std::uint64_t> keys;   // a key once (two copies may share a glyph)
    for (std::size_t f = 0; f < fonts.size(); ++f) {
        for (const Glyph& glyph : fonts[f].glyphs) {
            if (std::find(keys.begin(), keys.end(), glyph.key) != keys.end()) continue;
            keys.push_back(glyph.key);
            work.emplace_back(f, &glyph);
        }
    }
    if (progress != nullptr) {
        progress->done = 0;
        progress->total = static_cast<int>(work.size());
    }
    // the glyphs are drawn on every core (seconds at 4K instead of tens): each worker takes the next glyph and keeps its own counts
    std::atomic<std::size_t> next{0};
    std::mutex merge;
    auto worker = [&] {
        Result mine;
        for (std::size_t i; (i = next.fetch_add(1)) < work.size();) {
            if (progress != nullptr) ++progress->done;
            const Glyph& glyph = *work[i].second;
            if (glyph.width <= 0 || glyph.height <= 0 || glyph.layers.empty() || !exact(glyph)) {
                ++mine.skipped;
                continue;
            }
            png::Image drawn;
            if (font_redraw::draw(redraws[work[i].first], glyph, scale, drawn)) {
                ++mine.redrawn;
            } else {
                drawn = rasterise(glyph, scale, 16);
            }
            png::Image picture(pow2(glyph.width) * scale, pow2(glyph.height) * scale);
            for (int y = 0; y < drawn.height; ++y) {
                std::copy_n(drawn.rgba.data() + static_cast<std::size_t>(y) * drawn.width * 4, static_cast<std::size_t>(drawn.width) * 4,
                            picture.rgba.data() + static_cast<std::size_t>(y) * picture.width * 4);
            }
            char key[17];
            std::snprintf(key, sizeof key, "%016llx", static_cast<unsigned long long>(glyph.key));
            std::string error;
            if (png::write(out / (std::string(key) + ".png"), picture, true, error)) {
                ++mine.written;
            } else {
                ++mine.failed;
                if (mine.error.empty()) mine.error = fonts[work[i].first].name + ": " + error;
            }
        }
        const std::lock_guard<std::mutex> lock(merge);
        result.written += mine.written;
        result.redrawn += mine.redrawn;
        result.skipped += mine.skipped;
        result.failed += mine.failed;
        if (result.error.empty()) result.error = mine.error;
    };
    const unsigned cores = std::clamp(std::thread::hardware_concurrency(), 1u, 16u);
    std::vector<std::thread> threads;
    for (unsigned t = 1; t < cores; ++t) threads.emplace_back(worker);
    worker();
    for (std::thread& t : threads) t.join();
    // Arcade COMPETITION's medals, drawn at the set's scale (medal_redraw.hpp)
    for (const medal_redraw::Medal& medal : medal_redraw::kMedals) {
        char key[17];
        std::snprintf(key, sizeof key, "%016llx", static_cast<unsigned long long>(medal.key));
        std::string error;
        if (png::write(out / (std::string(key) + ".png"), medal_redraw::draw(medal, scale), true, error)) {
            ++result.written;
        } else {
            fail(std::string("medal ") + key + ": " + error);
        }
    }
    if (paused_redraw::Source paused; paused_redraw::load(fnt_dir / paused_redraw::kFile, paused)) {   // the pause menu's PAUSED title (paused_redraw.hpp)
        char key[17];
        std::snprintf(key, sizeof key, "%016llx", static_cast<unsigned long long>(paused_redraw::kKey));
        std::string error;
        if (png::write(out / (std::string(key) + ".png"), paused_redraw::draw(paused, scale), true, error)) {
            ++result.written;
        } else {
            fail(std::string("paused ") + key + ": " + error);
        }
    }
    if (result.fonts == 0) fail("no font files in " + fnt_dir.string());
    if (result.failed == 0) write_stamp(fnt_dir, out, scale);
    return result;
}

bool write_stamp(const fs::path& fnt_dir, const fs::path& out, int scale) {
    std::ofstream stamp(out / "stamp.txt", std::ios::trunc);
    stamp << "vector-fonts " << kVersion << "\nscale " << std::clamp(scale, kMinScale, kMaxScale) << "\nfonts " << fonts_hash(fnt_dir) << "\n";
    return static_cast<bool>(stamp);
}

bool is_current(const fs::path& fnt_dir, const fs::path& out, int scale) {
    std::ifstream stamp(out / "stamp.txt");
    std::string a, b, c, hash;
    int version = 0, made = 0;
    if (!(stamp >> a >> version >> b >> made >> c >> hash) || a != "vector-fonts" || b != "scale" || c != "fonts" || version != kVersion) {
        return false;
    }
    return made == std::clamp(scale, kMinScale, kMaxScale) && !hash.empty() && hash == fonts_hash(fnt_dir);
}

}  // namespace thpsource2::vector_font
