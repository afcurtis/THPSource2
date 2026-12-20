#pragma once

// The seven glyphs ResourceKit::font_parse adds to a 59-glyph font (font_extension_codes.hpp): ( ) < > tick up down. One source for the game
// (resource_kit.cpp) and the launcher's vector-font set (core/vector_font.cpp), so the launcher's texture keys are the ones the game uploads.
//
// Each is a polygon in INGAME1's capital frame (body rows 1..10: top line y 1, baseline y 11, x from 1), scaled to the font's own body: the rows
// of its 'A' (glyph 0) holding a colour brighter than half way from the palette's darkest to its brightest. A pixel whose centre is inside is the
// font's brightest colour, leaned as the fonts' italics (kLean), the clear pixels around them its darkest (a rim as wide as the 'A''s on each side), and the glyph stands where the 'A''s
// body stands. scripts/play/fonts/outlines.py draws the same polygons for the vector set (glyph_left_paren and the rest: keep the two alike).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace opentony::runtime::font_extensions {

struct AddedGlyph {
    int width = 0;
    int height = 0;
    int base = 0;                    // rows from the glyph's top down to the baseline (the record's third byte)
    std::vector<std::uint8_t> cell;  // palette indices, width x height, row by row; 0 clear
};

struct Point {
    double x;
    double y;
};

// the outlines, in glyph order 59..65 (shared with outlines.py)
inline const std::vector<Point>& added_outline(int i) {
    static const std::array<std::vector<Point>, 7> kOutlines = {{
        {{7.5, 1}, {4, 1}, {1, 4.2}, {1, 7.8}, {4, 11}, {7.5, 11}, {7.5, 8.4}, {5.4, 8.4}, {4.2, 7.2}, {4.2, 4.8}, {5.4, 3.6}, {7.5, 3.6}},   // (
        {{1, 1}, {4.5, 1}, {7.5, 4.2}, {7.5, 7.8}, {4.5, 11}, {1, 11}, {1, 8.4}, {3.1, 8.4}, {4.3, 7.2}, {4.3, 4.8}, {3.1, 3.6}, {1, 3.6}},   // )
        {{1, 6}, {7.5, 1}, {11.5, 1}, {5, 6}, {11.5, 11}, {7.5, 11}},   // <
        {{11.5, 6}, {5, 1}, {1, 1}, {7.5, 6}, {1, 11}, {5, 11}},   // >
        {{1, 6}, {4.2, 6}, {5.2, 7.4}, {9, 1}, {12.4, 1}, {6.6, 11}, {3.8, 11}},   // tick (a check mark)
        {{6.25, 1}, {11.5, 7}, {11.5, 11}, {6.25, 5}, {1, 11}, {1, 7}},   // up
        {{6.25, 11}, {11.5, 5}, {11.5, 1}, {6.25, 7}, {1, 1}, {1, 5}},   // down
    }};
    return kOutlines[static_cast<std::size_t>(i)];
}

inline bool inside(const std::vector<Point>& poly, double x, double y) {
    bool in = false;
    for (std::size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const Point a = poly[i], b = poly[j];
        if ((a.y > y) != (b.y > y) && x < a.x + (y - a.y) / (b.y - a.y) * (b.x - a.x)) in = !in;
    }
    return in;
}

// the lean of the added glyphs (x per row up from the baseline): the fonts that get them lean 0.15 to 0.275 (INGAME1 0.195)
constexpr double kLean = 0.2;

inline int palette_level(std::uint16_t c) { return (c & 31) + ((c >> 5) & 31) + ((c >> 10) & 31); }

// palette: the font's 16 colours (0 is clear; either the file's or the game's converted ones: the level is the same). a_index: glyph 0's palette
// indices, a_width x a_height; a_base its third byte.
inline std::vector<AddedGlyph> added_glyphs(const std::array<std::uint16_t, 16>& palette, int a_width, int a_height, int a_base,
                                            const std::vector<std::uint8_t>& a_index) {
    // the stroke the brightest entry, the rim the darkest (index 0 is clear); the first of equals
    std::uint8_t ink = 1, rim = 1;
    int brightest = -1, darkest = 1 << 20;
    for (std::uint8_t k = 1; k < 16; ++k) {
        if (palette[k] == 0) continue;
        const int level = palette_level(palette[k]);
        if (level > brightest) {
            brightest = level;
            ink = k;
        }
        if (level < darkest) {
            darkest = level;
            rim = k;
        }
    }
    // the 'A''s body: its first and last row with a colour above half way; its rim: how far the opaque pixels reach past the body above, below
    // (the first and last rows) and to the left and right (the middle of the body rows' reaches), 1 to 3 (MAINF's drop shadow: 3 right and below)
    auto at = [&](int x, int y) { return a_index[static_cast<std::size_t>(y * a_width + x)]; };
    auto in_body = [&](int x, int y) { return at(x, y) != 0 && palette_level(palette[at(x, y)]) * 2 > brightest + darkest; };
    int top = -1, bottom = -1, first = -1, last = -1;
    std::vector<int> lefts, rights;
    for (int y = 0; y < a_height; ++y) {
        int b0 = -1, b1 = -1, o0 = -1, o1 = -1;
        for (int x = 0; x < a_width; ++x) {
            if (at(x, y) != 0) {
                if (o0 < 0) o0 = x;
                o1 = x;
            }
            if (in_body(x, y)) {
                if (b0 < 0) b0 = x;
                b1 = x;
            }
        }
        if (o0 >= 0) {
            if (first < 0) first = y;
            last = y;
        }
        if (b0 >= 0) {
            if (top < 0) top = y;
            bottom = y;
            lefts.push_back(b0 - o0);
            rights.push_back(o1 - b1);
        }
    }
    if (top < 0) {
        top = first = 1;
        bottom = last = std::max(1, a_height - 2);
        lefts = rights = {1};
    }
    auto reach = [](int v) { return std::clamp(v, 1, 3); };
    auto middle = [&](std::vector<int> v) {
        std::sort(v.begin(), v.end());
        return reach(v[v.size() / 2]);
    };
    const int rim_t = reach(top - first), rim_b = reach(last - bottom), rim_l = middle(lefts), rim_r = middle(rights);
    const int body = std::max(3, bottom - top + 1);
    const double k = body / 10.0;

    std::vector<AddedGlyph> out;
    for (int i = 0; i < 7; ++i) {
        const std::vector<Point>& poly = added_outline(i);
        double right = 0;
        for (const Point& p : poly) right = std::max(right, p.x);
        AddedGlyph g;
        g.width = rim_l + static_cast<int>(std::ceil((right - 1 + kLean * 10) * k)) + rim_r;
        g.height = rim_t + body + rim_b;
        g.base = a_base - bottom + rim_t + body - 1;   // the body's last row level with the 'A''s
        g.cell.assign(static_cast<std::size_t>(g.width * g.height), 0);
        for (int y = 0; y < g.height; ++y) {
            const double dy = 1 + (y + 0.5 - rim_t) / k;
            for (int x = 0; x < g.width; ++x) {
                if (inside(poly, 1 + (x + 0.5 - rim_l) / k - kLean * (11 - dy), dy)) g.cell[static_cast<std::size_t>(y * g.width + x)] = ink;
            }
        }
        // the rim: a clear pixel up to rim_l right of a body pixel, rim_r left of one, rim_t below one, rim_b above one
        if (rim != ink) {
            std::vector<std::uint8_t> near(g.cell.size(), 0);
            for (int y = 0; y < g.height; ++y) {
                for (int x = 0; x < g.width; ++x) {
                    if (g.cell[static_cast<std::size_t>(y * g.width + x)] != ink) continue;
                    for (int ny = std::max(0, y - rim_t); ny <= std::min(g.height - 1, y + rim_b); ++ny) {
                        for (int nx = std::max(0, x - rim_l); nx <= std::min(g.width - 1, x + rim_r); ++nx) near[static_cast<std::size_t>(ny * g.width + nx)] = 1;
                    }
                }
            }
            for (std::size_t c = 0; c < g.cell.size(); ++c) {
                if (g.cell[c] == 0 && near[c] != 0) g.cell[c] = rim;
            }
        }
        out.push_back(std::move(g));
    }
    return out;
}

}  // namespace opentony::runtime::font_extensions
