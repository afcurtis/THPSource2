// THPSource2 launcher: a font's style measured from its glyphs (plans fonts.md F4). Portable (no game code), so the native tests run it as is.
//
// A redrawn glyph is a shape (font_redraw.hpp), the letter's body, drawn in its font's style: the body filled with a vertical gradient through the
// colours the original has on each row, and around it the rim, the body grown outward by the rim's width; both lit across the stroke. (INGAME1's
// counters and the gaps between its strokes are rim, not transparent: the body is the fill pixels, not the opaque ones.) The style belongs to the font, not the glyph: every glyph gets the same rim width and gradient,
// which is where the remaster's evenness comes from. The drop shadow is not in the picture: the game draws it from the same sprite (plan F1 facts).
//
// Measured, not typed in: a palette colour is rim when most of its pixels touch the outside (transparent or the picture's edge); the rim's width on each
// side is the mean run of rim pixels from the outside in, counted where the run ends at a fill pixel. The chrome is lit from one side across each
// stroke as well as banded by row (INGAME1's rows run bright on a stroke's left to dark on its right), so a pixel's colour is fitted (least squares,
// over the glyphs that stand on the font's common base row) as its row's stop plus the light: a colour per unit of the outward normal's x and y,
// the normal pointing away from the body (the fill pixels) at the nearest place it ends. The rim the same, one colour plus its light.
#pragma once

#include "vector_font.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace thpsource2::font_style {

struct Rgb {
    double r = 0, g = 0, b = 0;   // 0..255
};

struct Style {
    std::string font;
    int cap_rows = 0;                        // the base row most glyphs stand on (their body is rows 0..cap_rows-1)
    std::vector<std::uint16_t> rim_colours;  // the palette colours that are rim
    double rim_left = 0, rim_right = 0, rim_top = 0, rim_bottom = 0;   // the measured runs, glyph pixels
    double rim = 0;                          // the rim's width across the outline: the runs' mean, then fitted to the opaque pixels (font_redraw)
    double rim_dx = 0, rim_dy = 0;           // the rim is the body moved by this much, grown by `rim`: thicker on the side the offset points to
    Rgb rim_rgb;                             // the rim's colour where the normal is 0 (mean of its pixels when the fit fails)
    Rgb rim_nx, rim_ny;                      // the rim's light: added per unit of the outward normal's x, y
    std::vector<Rgb> stops;                  // the fill's colour at the middle of each body row where the normal is 0, cap_rows of them
    Rgb fill_nx, fill_ny;                    // the fill's light
    bool glow = false;                       // the rim is a glow: round, coloured by the distance from the body (`glow` in the hints)
    std::vector<Rgb> glow_profile;           // the rim's colour by distance from the body's pixels, every half pixel from 0
    std::vector<Rgb> depth_profile;          // a glow font's fill by depth: the colour by distance from the nearest pixel not body, every half pixel
    double slant = 0;                        // the font's upright strokes: x per y, y down (an italic's is negative; font_redraw measures it)
};

bool is_rim(const Style& style, std::uint16_t psx);

// A PlayStation colour's level, 0..31: (2 r + 3 g + b) / 6 of its 5-bit channels
int level(std::uint16_t psx);

// The style of a font's glyphs; empty stops when the font has no fill (all rim). `core` >= 0: the colours below that level are rim (a glow
// font's dark halo), not the ones touching the outside; `cap` > 0: the row the capitals stand on, not the commonest
Style measure(const vector_font::Font& font, int core = -1, int cap = -1);

// The fill colour at y (glyph pixel units, from the picture's top) of a glyph standing on `base`, `rows` tall: the gradient by body row. A glyph that
// is much shorter than the body (a dash, an underline) gets the whole gradient over its own rows instead.
Rgb fill_at(const Style& style, double y, int base, int rows, double nx = 0, double ny = 0);
// A glow's colour at `d` glyph pixels outside the body (the profile, from the body's edge)
Rgb glow_at(const Style& style, double d);
// A glow font's fill at `d` glyph pixels inside the body
Rgb depth_at(const Style& style, double d);
// The rim's colour where the outward normal is (nx, ny)
Rgb rim_at(const Style& style, double nx, double ny);

// One line a number, for the plan's Standing facts and the test's report
std::string describe(const Style& style);

}  // namespace thpsource2::font_style
