// THPSource2 launcher: a font's style measured from its glyphs (plans fonts.md F4)
#include "font_style.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

namespace thpsource2::font_style {

namespace {

Rgb rgb_of(std::uint16_t psx) {
    const std::uint32_t c = vector_font::psx_rgba(psx);
    return {static_cast<double>(c & 0xff), static_cast<double>((c >> 8) & 0xff), static_cast<double>((c >> 16) & 0xff)};
}

// The outward normal at pixel (x, y), from the body (the fill pixels): for a fill pixel the unit direction to the nearest pixel that is not fill,
// for a rim pixel the unit direction from the nearest fill pixel to it; the ties averaged; (0, 0) when there is none within 6
void outward(const Style& style, const vector_font::Glyph& g, int x, int y, bool fill, double& nx, double& ny) {
    auto is_fill = [&](int qx, int qy) {
        if (qx < 0 || qy < 0 || qx >= g.width || qy >= g.height) return false;
        const std::uint16_t c = g.psx[static_cast<std::size_t>(qy * g.width + qx)];
        return c != 0 && !is_rim(style, c);
    };
    int best = 1 << 30;
    double sx = 0, sy = 0;
    for (int dy = -6; dy <= 6; ++dy) {
        for (int dx = -6; dx <= 6; ++dx) {
            if ((dx == 0 && dy == 0) || is_fill(x + dx, y + dy) == fill) continue;
            const int d2 = dx * dx + dy * dy;
            if (d2 < best) best = d2, sx = 0, sy = 0;
            if (d2 == best) {
                const double l = std::sqrt(static_cast<double>(d2));
                sx += dx / l, sy += dy / l;
            }
        }
    }
    if (!fill) sx = -sx, sy = -sy;
    const double l = std::sqrt(sx * sx + sy * sy);
    nx = l > 1e-9 ? sx / l : 0;
    ny = l > 1e-9 ? sy / l : 0;
}

// Least squares: rows of features against three right-hand sides; false when singular
bool solve(const std::vector<std::vector<double>>& rows, const std::vector<Rgb>& rhs, std::vector<Rgb>& out) {
    if (rows.empty()) return false;
    const std::size_t n = rows.front().size();
    std::vector<std::vector<double>> a(n, std::vector<double>(n + 3, 0));
    for (std::size_t k = 0; k < rows.size(); ++k) {
        for (std::size_t i = 0; i < n; ++i) {
            for (std::size_t j = 0; j < n; ++j) a[i][j] += rows[k][i] * rows[k][j];
            a[i][n] += rows[k][i] * rhs[k].r;
            a[i][n + 1] += rows[k][i] * rhs[k].g;
            a[i][n + 2] += rows[k][i] * rhs[k].b;
        }
    }
    for (std::size_t c = 0; c < n; ++c) {
        std::size_t pivot = c;
        for (std::size_t r = c + 1; r < n; ++r) {
            if (std::abs(a[r][c]) > std::abs(a[pivot][c])) pivot = r;
        }
        if (std::abs(a[pivot][c]) < 1e-9) return false;
        std::swap(a[c], a[pivot]);
        for (std::size_t r = 0; r < n; ++r) {
            if (r == c) continue;
            const double f = a[r][c] / a[c][c];
            for (std::size_t j = c; j < n + 3; ++j) a[r][j] -= f * a[c][j];
        }
    }
    out.assign(n, {});
    for (std::size_t i = 0; i < n; ++i) out[i] = {a[i][n] / a[i][i], a[i][n + 1] / a[i][i], a[i][n + 2] / a[i][i]};
    return true;
}

// Mean colours by bin up to the last bin with a pixel; an empty bin takes its nearest neighbour's
std::vector<Rgb> profile(const std::vector<Rgb>& sum, const std::vector<int>& n) {
    int last = -1;
    for (int i = 0; i < static_cast<int>(n.size()); ++i) {
        if (n[static_cast<std::size_t>(i)] > 0) last = i;
    }
    std::vector<Rgb> out(static_cast<std::size_t>(last + 1));
    for (int i = 0; i <= last; ++i) {
        int k = -1;
        for (int step = 0; k < 0; ++step) {
            for (int c : {i - step, i + step}) {
                if (k < 0 && c >= 0 && c <= last && n[static_cast<std::size_t>(c)] > 0) k = c;
            }
        }
        const Rgb& s = sum[static_cast<std::size_t>(k)];
        const double c = n[static_cast<std::size_t>(k)];
        out[static_cast<std::size_t>(i)] = {s.r / c, s.g / c, s.b / c};
    }
    return out;
}

}  // namespace

bool is_rim(const Style& style, std::uint16_t psx) {
    return std::find(style.rim_colours.begin(), style.rim_colours.end(), psx) != style.rim_colours.end();
}

int level(std::uint16_t psx) { return ((psx & 31) * 2 + ((psx >> 5) & 31) * 3 + ((psx >> 10) & 31)) / 6; }

Style measure(const vector_font::Font& font, int core, int cap) {
    Style style;
    style.font = font.name;
    // rim colours: most of their pixels touch the outside
    std::map<std::uint16_t, std::pair<int, int>> seen;   // colour -> pixels, pixels touching the outside
    std::map<int, int> bases;
    for (const vector_font::Glyph& g : font.glyphs) {
        if (g.width <= 0 || g.height <= 0) continue;
        ++bases[g.base];
        auto at = [&g](int x, int y) -> std::uint16_t {
            return x < 0 || y < 0 || x >= g.width || y >= g.height ? 0 : g.psx[static_cast<std::size_t>(y * g.width + x)];
        };
        for (int y = 0; y < g.height; ++y) {
            for (int x = 0; x < g.width; ++x) {
                const std::uint16_t c = at(x, y);
                if (c == 0) continue;
                auto& [n, edge] = seen[c];
                ++n;
                if (at(x - 1, y) == 0 || at(x + 1, y) == 0 || at(x, y - 1) == 0 || at(x, y + 1) == 0) ++edge;
            }
        }
    }
    for (const auto& [c, counts] : seen) {
        if (core >= 0 ? level(c) < core : counts.second * 5 >= counts.first * 2) style.rim_colours.push_back(c);   // 40 %: INGAME1's rim colours are 57-100 %, its fill 7-26 %
    }
    int best = 0;
    for (const auto& [base, n] : bases) {
        if (n > best) best = n, style.cap_rows = base;
    }
    if (cap > 0) style.cap_rows = cap;
    // the glow's profile: each rim pixel's colour by its distance from the nearest body pixel (centre to centre, so 1 is next to it), every
    // half pixel; the bins no pixel falls in take their neighbour's
    {
        std::vector<Rgb> sum(16);
        std::vector<int> n(16, 0);
        for (const vector_font::Glyph& g : font.glyphs) {
            auto body = [&](int x, int y) {
                if (x < 0 || y < 0 || x >= g.width || y >= g.height) return false;
                const std::uint16_t c = g.psx[static_cast<std::size_t>(y * g.width + x)];
                return c != 0 && !is_rim(style, c);
            };
            for (int y = 0; y < g.height; ++y) {
                for (int x = 0; x < g.width; ++x) {
                    const std::uint16_t c = g.psx[static_cast<std::size_t>(y * g.width + x)];
                    if (c == 0 || !is_rim(style, c)) continue;
                    double d2 = 1e9;
                    for (int dy = -7; dy <= 7; ++dy) {
                        for (int dx = -7; dx <= 7; ++dx) {
                            if (body(x + dx, y + dy)) d2 = std::min(d2, static_cast<double>(dx * dx + dy * dy));
                        }
                    }
                    if (d2 > 1e8) continue;
                    const int bin = std::min(15, static_cast<int>(std::lround(std::sqrt(d2) * 2)));
                    const Rgb v = rgb_of(c);
                    sum[static_cast<std::size_t>(bin)].r += v.r, sum[static_cast<std::size_t>(bin)].g += v.g, sum[static_cast<std::size_t>(bin)].b += v.b;
                    ++n[static_cast<std::size_t>(bin)];
                }
            }
        }
        style.glow_profile = profile(sum, n);
        // the same inside: each body pixel's colour by its distance from the nearest pixel that is not body
        std::vector<Rgb> in_sum(16);
        std::vector<int> in_n(16, 0);
        for (const vector_font::Glyph& g : font.glyphs) {
            auto body = [&](int x, int y) {
                if (x < 0 || y < 0 || x >= g.width || y >= g.height) return false;
                const std::uint16_t c = g.psx[static_cast<std::size_t>(y * g.width + x)];
                return c != 0 && !is_rim(style, c);
            };
            for (int y = 0; y < g.height; ++y) {
                for (int x = 0; x < g.width; ++x) {
                    if (!body(x, y)) continue;
                    double d2 = 1e9;
                    for (int dy = -7; dy <= 7; ++dy) {
                        for (int dx = -7; dx <= 7; ++dx) {
                            if (!body(x + dx, y + dy)) d2 = std::min(d2, static_cast<double>(dx * dx + dy * dy));
                        }
                    }
                    const int bin = std::min(15, static_cast<int>(std::lround(std::sqrt(d2) * 2)));
                    const Rgb v = rgb_of(g.psx[static_cast<std::size_t>(y * g.width + x)]);
                    in_sum[static_cast<std::size_t>(bin)].r += v.r, in_sum[static_cast<std::size_t>(bin)].g += v.g, in_sum[static_cast<std::size_t>(bin)].b += v.b;
                    ++in_n[static_cast<std::size_t>(bin)];
                }
            }
        }
        style.depth_profile = profile(in_sum, in_n);
    }
    // rim widths, side by side: the run of rim pixels from the outside in, where it ends at a fill pixel within 4
    double sum[4] = {0, 0, 0, 0};
    int count[4] = {0, 0, 0, 0};
    Rgb rim_sum;
    int rim_n = 0;
    std::vector<Rgb> row_sum(static_cast<std::size_t>(std::max(style.cap_rows, 0)));
    std::vector<int> row_n(row_sum.size(), 0);
    struct Sample {
        int row;
        double nx, ny;
        Rgb c;
    };
    std::vector<Sample> fill_samples, rim_samples;
    for (const vector_font::Glyph& g : font.glyphs) {
        if (g.width <= 0 || g.height <= 0) continue;
        auto at = [&g](int x, int y) -> std::uint16_t {
            return x < 0 || y < 0 || x >= g.width || y >= g.height ? 0 : g.psx[static_cast<std::size_t>(y * g.width + x)];
        };
        static constexpr int kStep[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};   // into the glyph from its left, right, top, bottom side
        for (int y = 0; y < g.height; ++y) {
            for (int x = 0; x < g.width; ++x) {
                const std::uint16_t c = at(x, y);
                if (c == 0) continue;
                const bool cap = g.base == style.cap_rows && g.height == style.cap_rows;
                double nx = 0, ny = 0;
                if (cap) outward(style, g, x, y, !is_rim(style, c), nx, ny);
                if (is_rim(style, c)) {
                    const Rgb v = rgb_of(c);
                    rim_sum.r += v.r, rim_sum.g += v.g, rim_sum.b += v.b;
                    ++rim_n;
                    if (cap) rim_samples.push_back({y, nx, ny, v});
                } else if (cap) {
                    const Rgb v = rgb_of(c);
                    Rgb& s = row_sum[static_cast<std::size_t>(y)];
                    s.r += v.r, s.g += v.g, s.b += v.b;
                    ++row_n[static_cast<std::size_t>(y)];
                    fill_samples.push_back({y, nx, ny, v});
                }
                for (int side = 0; side < 4; ++side) {
                    const int dx = kStep[side][0], dy = kStep[side][1];
                    if (at(x - dx, y - dy) != 0) continue;   // not where the outside meets the glyph on this side
                    int run = 0;
                    while (run <= 4 && at(x + dx * run, y + dy * run) != 0 && is_rim(style, at(x + dx * run, y + dy * run))) ++run;
                    const std::uint16_t end = at(x + dx * run, y + dy * run);
                    if (run >= 1 && run <= 4 && end != 0 && !is_rim(style, end)) {
                        sum[side] += run;
                        ++count[side];
                    }
                }
            }
        }
    }
    auto mean = [&](int side) { return count[side] ? sum[side] / count[side] : 0.0; };
    style.rim_left = mean(0), style.rim_right = mean(1), style.rim_top = mean(2), style.rim_bottom = mean(3);
    style.rim = (style.rim_left + style.rim_right + style.rim_top + style.rim_bottom) / 4;
    style.rim_dx = (style.rim_right - style.rim_left) / 2;
    style.rim_dy = (style.rim_bottom - style.rim_top) / 2;
    if (rim_n) style.rim_rgb = {rim_sum.r / rim_n, rim_sum.g / rim_n, rim_sum.b / rim_n};
    // the gradient: rows with fill keep their mean, rows without take their nearest neighbours'
    const int rows = static_cast<int>(row_sum.size());
    std::vector<int> have;
    for (int y = 0; y < rows; ++y) {
        if (row_n[static_cast<std::size_t>(y)] > 0) have.push_back(y);
    }
    if (have.empty()) return style;
    style.stops.resize(row_sum.size());
    for (int y = 0; y < rows; ++y) {
        int near = have.front();
        for (int h : have) {
            if (std::abs(h - y) < std::abs(near - y)) near = h;
        }
        const Rgb& s = row_sum[static_cast<std::size_t>(near)];
        const double n = row_n[static_cast<std::size_t>(near)];
        style.stops[static_cast<std::size_t>(y)] = {s.r / n, s.g / n, s.b / n};
    }
    // the light: the rows that have fill and the normal's x, y against the fill colours; the rim's one colour and its light
    std::vector<int> column(row_sum.size(), -1);
    for (std::size_t i = 0; i < have.size(); ++i) column[static_cast<std::size_t>(have[i])] = static_cast<int>(i);
    std::vector<std::vector<double>> features;
    std::vector<Rgb> colours;
    for (const Sample& sm : fill_samples) {
        std::vector<double> f(have.size() + 2, 0);
        f[static_cast<std::size_t>(column[static_cast<std::size_t>(sm.row)])] = 1;
        f[have.size()] = sm.nx;
        f[have.size() + 1] = sm.ny;
        features.push_back(std::move(f));
        colours.push_back(sm.c);
    }
    std::vector<Rgb> solved;
    if (solve(features, colours, solved)) {
        for (std::size_t i = 0; i < have.size(); ++i) style.stops[static_cast<std::size_t>(have[i])] = solved[i];
        for (int y = 0; y < rows; ++y) {   // rows without fill: the nearest fitted row
            if (column[static_cast<std::size_t>(y)] >= 0) continue;
            int near = have.front();
            for (int h : have) {
                if (std::abs(h - y) < std::abs(near - y)) near = h;
            }
            style.stops[static_cast<std::size_t>(y)] = style.stops[static_cast<std::size_t>(near)];
        }
        style.fill_nx = solved[have.size()];
        style.fill_ny = solved[have.size() + 1];
    }
    features.clear();
    colours.clear();
    for (const Sample& sm : rim_samples) {
        features.push_back({1, sm.nx, sm.ny});
        colours.push_back(sm.c);
    }
    if (solve(features, colours, solved)) {
        style.rim_rgb = solved[0];
        style.rim_nx = solved[1];
        style.rim_ny = solved[2];
    }
    return style;
}

namespace {

Rgb lit(Rgb c, const Rgb& lx, const Rgb& ly, double nx, double ny) {
    return {std::clamp(c.r + lx.r * nx + ly.r * ny, 0.0, 255.0), std::clamp(c.g + lx.g * nx + ly.g * ny, 0.0, 255.0),
            std::clamp(c.b + lx.b * nx + ly.b * ny, 0.0, 255.0)};
}

}  // namespace

namespace {

Rgb along(const std::vector<Rgb>& prof, double at) {
    at = std::clamp(at, 0.0, static_cast<double>(prof.size() - 1));
    const std::size_t i = static_cast<std::size_t>(at), j = std::min(i + 1, prof.size() - 1);
    const double t = at - static_cast<double>(i);
    const Rgb& a = prof[i];
    const Rgb& b = prof[j];
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

}  // namespace

Rgb glow_at(const Style& style, double d) {
    if (style.glow_profile.empty()) return style.rim_rgb;
    return along(style.glow_profile, (d + 0.5) * 2);   // d from the body's outline; the profile from a body pixel's centre, half a pixel in
}

Rgb depth_at(const Style& style, double d) {
    if (style.depth_profile.empty()) return style.rim_rgb;
    return along(style.depth_profile, (d + 0.5) * 2);   // d inside the outline; the profile from the outside pixel's centre
}

Rgb rim_at(const Style& style, double nx, double ny) { return lit(style.rim_rgb, style.rim_nx, style.rim_ny, nx, ny); }

Rgb fill_at(const Style& style, double y, int base, int rows, double nx, double ny) {
    if (style.stops.empty()) return rim_at(style, nx, ny);
    const int cap = static_cast<int>(style.stops.size());
    double r;   // the body row, in row units, 0 = the middle of the top row
    if (rows * 4 < cap * 3) {
        r = (y / std::max(rows, 1)) * cap - 0.5;
    } else {
        r = y - (base - cap) - 0.5;
    }
    r = std::clamp(r, 0.0, static_cast<double>(cap - 1));
    const int i = std::min(static_cast<int>(r), cap - 1), j = std::min(i + 1, cap - 1);
    const double t = r - i;
    const Rgb& a = style.stops[static_cast<std::size_t>(i)];
    const Rgb& b = style.stops[static_cast<std::size_t>(j)];
    return lit({a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}, style.fill_nx, style.fill_ny, nx, ny);
}

std::string describe(const Style& style) {
    char line[256];
    std::string out = style.font + ": body " + std::to_string(style.cap_rows) + " rows, rim colours";
    for (std::uint16_t c : style.rim_colours) {
        std::snprintf(line, sizeof line, " %04x", c);
        out += line;
    }
    std::snprintf(line, sizeof line,
                  "\n  rim %.2f (left %.2f right %.2f top %.2f bottom %.2f; fill offset %.2f, %.2f), colour %.0f %.0f %.0f, light x %.0f y %.0f; slant %.3f"
                  "\n  fill light x %.0f %.0f %.0f, y %.0f %.0f %.0f; stops",
                  style.rim, style.rim_left, style.rim_right, style.rim_top, style.rim_bottom, style.rim_dx, style.rim_dy, style.rim_rgb.r, style.rim_rgb.g,
                  style.rim_rgb.b, style.rim_nx.r, style.rim_ny.r, style.slant, style.fill_nx.r, style.fill_nx.g, style.fill_nx.b, style.fill_ny.r,
                  style.fill_ny.g, style.fill_ny.b);
    out += line;
    for (const Rgb& s : style.stops) {
        std::snprintf(line, sizeof line, " %02x%02x%02x", static_cast<int>(std::lround(s.r)), static_cast<int>(std::lround(s.g)),
                      static_cast<int>(std::lround(s.b)));
        out += line;
    }
    if (!style.glow_profile.empty()) {
        out += style.glow ? "\n  glow" : "\n  rim by distance";
        for (const Rgb& s : style.glow_profile) {
            std::snprintf(line, sizeof line, " %02x%02x%02x", static_cast<int>(std::lround(s.r)), static_cast<int>(std::lround(s.g)),
                          static_cast<int>(std::lround(s.b)));
            out += line;
        }
    }
    if (style.glow && !style.depth_profile.empty()) {
        out += "\n  fill by depth";
        for (const Rgb& s : style.depth_profile) {
            std::snprintf(line, sizeof line, " %02x%02x%02x", static_cast<int>(std::lround(s.r)), static_cast<int>(std::lround(s.g)),
                          static_cast<int>(std::lround(s.b)));
            out += line;
        }
    }
    return out;
}

}  // namespace thpsource2::font_style
