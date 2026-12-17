// THPSource2 launcher: a font's glyphs redrawn as clean outlines in the font's style (plans fonts.md F4). Portable (no game code).
//
// The shape is the letter's body, the glyph's fill pixels (the style's rim colours stripped: font_style.hpp). Each pixel outline of the body
// (vector_font::pixel_loops) becomes the polygon through the middles of its unit edges (the stairs' own
// diagonal) and its real corners (both runs 2 pixels or more), simplified (Douglas-Peucker, `tol`). A piece at least `long` pixels long is an edge: a straight line fitted to its points and snapped to
// horizontal, upright or the font's slant when it is close; a piece shorter than `straight` whose ends both turn less than 70 degrees is part of
// a bowl, not an edge. Two edges that meet make a sharp corner where their lines cross; a short run between two
// edges that turn a lot (a pixel corner cut off, under `chamfer` long) is a sharp corner too; anything else between two edges is a smooth curve through
// the run's points, leaving one edge along its line and arriving along the next. A loop with no edge is one smooth closed curve.
//
// The hints (core/font_hints/<FONT>.txt, embedded in the binary) change that with constraints, never coordinates:
//   # a comment
//   tol 0.6 | long 2.5 | straight 5 | chamfer 1.6 | radius 0.8 | slant -0.25      the font's numbers (slant: measured when not given)
//   glyph 14 O: tol 0.5; round 0.3 0.7; sharp 1.2; smooth 0.4; exact
//   corners round                                                          every edge corner a fillet (`sharp L.V` keeps one sharp)
//   bowls 5                                                                a 45-degree cut <= 5 long between square edges drawn as a round corner
//   flats 4                                                                a horizontal run of >= 4 pixels kept flat to its two end corners (and
//                                                                          of >= 3 on the top or bottom line or between two turns the same way;
//                                                                          an upright run's end where a 1-pixel cut parts it from the flat)
//   core 12 | glow | frame 16 13                                           the body is the colours of level 12 of 31 and up; the rim a glow;
//                                                                          drawn glyphs are drawn for row 16 and leaned about y 13 (INGAME1: 12 11)
//   italic                                                                 no edge upright: near upright or the slant, it leans at the slant
//   parallel 12                                                            diagonal edges of a loop within 12 degrees made parallel (a stroke's sides)
//   glyph 1 B: dent 0.1 0.4; radius 1.5; flat 0.0       a dip 0.4 deep in the middle of piece 0.1 (numbered before the dent; the vertices after
//                                                        it renumber, as the dump shows), corners and bowls of radius 1.5, piece 0.0 level
//   glyph 30 4: stem 0.4; notches                        piece 0.4 a straight edge at the slant (a stem's side, however short); the
//                                                        body's 1-pixel notches (outside pixels with the body on three sides) filled
//   glyph 10 K: straight 0.2 0.5                        the outline from vertex 0.2 to 0.5 one straight line between them (the vertices
//                                                        between dropped; `straight` and `dent` number the vertices as the fit before them)
//   glyph 0 A: grow 1 0.4                                                  loop 1 moved 0.4 outward from its centre (a 1-pixel counter opened)
//   glyph 0 A: draw M 0 11 L 4.6 1 ... Z M ... Z                           the body drawn, not fitted (plans fonts.md F4c): closed outlines of
//                                                                          M x y, L x y, C x1 y1 x2 y2 x y, Z, filled even-odd, drawn upright in a
//                                                                          capital's frame (body rows 1..10: top line y 1, baseline y 11, x the
//                                                                          picture's column at the baseline) and leaned by the font's slant about
//                                                                          the baseline, moved down by base - 12 rows. Several `draw`s add up.
//                                                                          Written by scripts/play/fonts/outlines.py, not by hand.
// Whatever the hints, no part of the shape goes above the body's top row or below its bottom row (a curve's overshoot made a letter stand higher
// or lower than its neighbours), or outside the picture's columns.
// `round L.V` makes vertex V of loop L (the simplified polygon's, in order, as `dump` prints them) a rounded corner of `radius`, `sharp L.V` a sharp
// corner, `smooth L.V` part of a curve (not an edge's end), `exact` draws the glyph as the original.
//
// The faithful measure: the glyph drawn at scale 1 (body and rim, 16 samples a pixel, alpha > 0.5) against the original's opaque pixels,
// intersection over union, where a pixel that differs counts half when the other picture has its value in a 4-neighbour (a half-pixel shift:
// straightening a 12-pixel stair flips about half its edge pixels, 0.1 of the union on its own) and whole otherwise (a stroke lost or added); and the colour drawn at the centre of each original fill pixel within the range of the original fill colours around it
// (3 x 3, widened by 2 of 31 levels).
#pragma once

#include "font_style.hpp"
#include "png.hpp"
#include "vector_font.hpp"

#include <map>
#include <string>
#include <vector>

namespace thpsource2::font_redraw {

// A cubic piece from (x0, y0) to (x3, y3), glyph pixel units (y down); a line has its controls on the chord
struct Piece {
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0, x2 = 0, y2 = 0, x3 = 0, y3 = 0;
    bool line = true;
};

using Loop = std::vector<Piece>;

struct GlyphHints {
    double tol = -1;                    // < 0: the font's
    bool exact = false;
    std::vector<std::pair<int, int>> round, sharp, smooth;   // (loop, vertex)
    std::vector<std::pair<int, int>> flat;                    // (loop, piece): the edge level
    std::vector<std::pair<int, int>> stem;                    // (loop, piece): a straight edge at the font's slant, however short
    std::vector<std::pair<std::pair<int, int>, std::pair<int, int>>> straight;   // (loop, vertex) to (loop, vertex): one line between them
    bool notches = false;                                     // a 1-pixel notch in the body (body on three sides) filled
    std::vector<std::pair<std::pair<int, int>, double>> dent; // (loop, piece), depth: a vertex at the piece's middle moved inward
    double radius = -1;                                       // < 0: the font's; also how far a bowl's round corner reaches along its edges
    std::vector<std::pair<int, double>> grow;                 // (loop, amount): the loop moved outward from its centre
    std::vector<Loop> drawn;                                  // `draw`: the glyph's outlines as written, upright (see the header), no fit
};

struct Hints {
    double tol = 0.6, long_edge = 2.5, straight = 5, chamfer = 1.6, radius = 0.8;
    bool round_corners = false;         // `corners round`: every corner between edges a fillet of `radius` unless `sharp`
    double bowls = 0;                   // `bowls 5`: a 45-degree cut up to 5 long between two edges at a right angle is a round corner
    int flats = 0;                      // `flats 4`: a horizontal run of 4 pixels or more is a flat edge to its ends (0: none)
    bool italic = false;                // `italic`: no edge stays upright; one near upright or the slant leans at the slant
    double parallel = 0;                // `parallel 12`: a glyph's diagonal edges within 12 degrees of each other made parallel (0: none)
    bool slant_given = false;
    double slant = 0;
    int core = -1;                      // `core 12`: the colours darker than 12 of 31 (font_style::level) are rim or glow, the rest the body
    bool glow = false;                  // `glow`: the rim is a glow, coloured by the distance from the body and round (font_style.hpp)
    int frame_cap = 12;                 // `frame 16 13`: a drawn glyph is drawn for a glyph standing on row 16, leaned about y 13
    double frame_pivot = 11;
    std::map<int, GlyphHints> glyphs;
};

// The text of a hints file; false with the first bad line in `error` (the hints are still the lines before it)
bool parse_hints(const std::string& text, Hints& hints, std::string& error);

// The embedded hints of a font by its name (INGAME1), empty when the font has none (it is not redrawn)
const std::string& embedded_hints(const std::string& font);

// The fit: the glyph's loops as pieces. `dump`, when given, gets each loop's simplified vertices (L.V x y kind) for writing hints.
// The edges snap to the style's slant.
std::vector<Loop> fit(const vector_font::Glyph& glyph, const font_style::Style& style, const Hints& hints, std::string* dump = nullptr);

// The font's slant: the median lean (x per y, y down) of its long near-upright fitted edges, weighted by length
double measure_slant(const vector_font::Font& font, const font_style::Style& style, const Hints& hints);

// The glyph drawn: the body filled with the style's fill, the rim around it, samples x samples a pixel, straight alpha, glyph width x height times scale
png::Image render(const std::vector<Loop>& shape, const vector_font::Glyph& glyph, const font_style::Style& style, int scale, int samples = 4);

struct Faithful {
    double iou = 0;      // the shape against the original's opaque pixels
    double colour = 0;   // the share of the original's fill pixels whose redrawn colour is within their neighbours' range
    bool drawn = false;  // the glyph's outlines are drawn (`draw`): designed to differ, so only the place is checked (a slip in the outlines)
    bool pass() const { return drawn ? iou >= kMinDrawn : iou >= 0.9 && colour >= kMinColour; }
    static constexpr double kMinColour = 0.8;
    static constexpr double kMinDrawn = 0.8;
};
Faithful faithful(const std::vector<Loop>& shape, const vector_font::Glyph& glyph, const font_style::Style& style);

// A font ready to redraw: its style, hints and slant, the rim's width and offset fitted to the opaque pixels. `hints` replaces the embedded
// hints (the tests); without either the font is not redrawn
struct Redraw {
    font_style::Style style;
    Hints hints;
    bool ok = false;     // the font has hints and they parsed
    std::string error;
};
Redraw prepare(const vector_font::Font& font, const std::string* hints = nullptr);

// The glyph redrawn at `scale` (picture of width x height times scale) when its hints do not say exact and it passes the faithful measure
bool draw(const Redraw& redraw, const vector_font::Glyph& glyph, int scale, png::Image& out, Faithful* measured = nullptr);

}  // namespace thpsource2::font_redraw
