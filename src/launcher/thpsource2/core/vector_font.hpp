// THPSource2 launcher: the game's fonts as vector glyphs (plans fonts.md, F2). Portable (no game code), so the native tests run it as is.
//
// A glyph of a .FNT is a 4-bit picture with the font's 16-colour PlayStation palette. Each colour is a region; the regions are stacked back to front
// (layer i = the union of the regions of colours i..n, outer colours first), so the layers drawn in order give each pixel its own colour and leave no seam
// between two colours. Each layer's pixel-edge outline is traced, and each corner of it becomes a quadratic curve unless both its edges are 2 pixels or
// longer (a real corner) or the curve would move a pixel centre to the other side (then the stair is kept). "Exact": sampled at every pixel centre, the
// layers give back that pixel's colour. trace() makes the glyphs exact by construction; exact() checks it, and build sets fall back to the stair outline
// for a layer that is not.
//
// The .FNT parse is copied from src/assets/fnt_asset.cpp (Font_Parse 0x00449cd0) rather than linked: that file pulls the runtime's PRE manager in.
#pragma once

#include "png.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace thpsource2::vector_font {

// The 14 letter fonts of the 15 the PC game loads (s2skata2, 3-pixel stat-bar pieces never drawn, stays original: plan F1)
const std::vector<std::string>& traced_fonts();

// One piece of a closed outline in glyph pixel units (y down). A quad's control point is (cx, cy). Every segment is monotone in y.
struct Segment {
    double x0 = 0, y0 = 0, cx = 0, cy = 0, x1 = 0, y1 = 0;
    bool quad = false;
};

struct Layer {
    std::uint16_t psx = 0;               // the PlayStation colour (STP bit kept: 0x8000 is opaque black; 0 is transparent and is no layer)
    std::uint32_t rgba = 0;              // the colour in 8 bits a channel, R in the low byte, alpha 0xff
    std::vector<Segment> outline;        // nonzero winding
    std::vector<Segment> smooth;         // "Smooth" (F3, after the person's look): the stairs as the line they stand for, real corners kept; not exact
};

struct Glyph {
    int index = 0;
    int width = 0, height = 0;           // the picture's pixels (record word 3 low byte, capped by the row stride; rows)
    std::uint64_t key = 0;               // the texture key of the game's upload (plan F1 Standing facts)
    std::vector<std::uint16_t> psx;      // the picture, row by row: the PlayStation colour of each pixel (0 = transparent)
    std::vector<Layer> layers;           // back to front
    // The row bands: for each row, the one colour other than the outermost layer's on that row, 0 when none, 0xffff when more than one.
    // `banded` when no row has more than one and at least two different band colours appear: the chrome, which "Smooth" (F4) may draw as a gradient.
    std::vector<std::uint16_t> row_band;
    bool banded = false;
    int curves = 0;                      // corners drawn as a curve
    int stairs = 0;                      // corners that could be a curve but were kept as a stair (a curve would move a pixel centre)
    bool stair_fallback = false;         // a layer was not exact with its curves and was traced again all stairs
};

struct Font {
    std::string name;
    std::vector<Glyph> glyphs;
};

// The PlayStation colour in 8 bits a channel (R low byte), alpha 0xff; 0 -> 0 (transparent)
std::uint32_t psx_rgba(std::uint16_t psx);

// A picture traced: `psx` is width x height PlayStation colours, row by row
Glyph trace(int width, int height, const std::vector<std::uint16_t>& psx);

// A .FNT file's bytes into its glyphs, each traced, with its key; false with `error` when the file is short or malformed
bool parse(const std::vector<std::uint8_t>& fnt, const std::string& name, Font& font, std::string& error);

// The colour the layers give at the point (x, y) in glyph pixel units: the last layer whose outline holds it, 0 when none
std::uint16_t colour_at(const Glyph& glyph, double x, double y);

// Every pixel centre gives back its colour; false with the first that does not in `why`
bool exact(const Glyph& glyph, std::string* why = nullptr);

// The glyph drawn at `scale` output pixels a glyph pixel, samples x samples a pixel (straight alpha). At scale 1 with 1 sample, the original picture.
png::Image rasterise(const Glyph& glyph, int scale, int samples, bool smooth = false);

// The glow fonts' look (Smooth): a blurred mask cut at one half for the shape, a Gaussian blend of the colours
png::Image rasterise_field(const Glyph& glyph, int scale, double shape_sigma, double colour_sigma);

// How a font is drawn in the set (picked by looking at each font's sheet, F3): Outline, a smooth rim around a smooth fill with the shades blended
// (the chrome and shadowed fonts); Glow, a smooth core grown evenly to the original's area, for the fonts whose letter is a bright core in a ragged
// dark glow; Exact, the traced layers as they are (the pad symbols: straight arrows that smoothing bends)
enum class Look { Exact, Outline, Glow };
Look look_of(const std::string& font);
png::Image draw(const Glyph& glyph, Look look, int scale);

// The curve check, on its own: the quadratic a -> corner -> b (a and b on the corner's two edges) leaves every pixel centre on the side it was
bool curve_keeps_pixels(double ax, double ay, double cx, double cy, double bx, double by);

// The set the game draws (plan F3): Data\VectorFonts\<key>.png, each glyph's layers drawn at `scale` (16 samples a pixel) on a picture of its texture's
// padded size times `scale` (the glyph top left, the padding transparent), so the texture pack takes it as the same shape. A glyph that is not exact
// is left out (the game draws its own).
constexpr int kVersion = 2;   // 2: the remaster looks (look_of)
constexpr int kMinScale = 2, kMaxScale = 10;

// The scale for a picture of `lines` lines: lines / 240 rounded up, kMinScale..kMaxScale; 0 (unknown) is 1080's
int scale_for_lines(int lines);

struct Result {
    int fonts = 0;       // .FNT files read
    int written = 0;     // glyph pictures written
    int skipped = 0;     // glyphs not exact, or empty
    int failed = 0;      // a file that would not parse, or a picture that would not write
    std::string error;   // the first failure
};

// The fonts are <fnt_dir>\<NAME>.FNT (the unpacked game files' data folder; any case). Replaces what `out` held, then writes the stamp
Result build(const std::filesystem::path& fnt_dir, const std::filesystem::path& out, int scale);
// `out` holds a set made by this version at `scale` from the fonts now in `fnt_dir` (stamp.txt: version, scale, the fonts' hash)
bool is_current(const std::filesystem::path& fnt_dir, const std::filesystem::path& out, int scale);
bool write_stamp(const std::filesystem::path& fnt_dir, const std::filesystem::path& out, int scale);

}  // namespace thpsource2::vector_font
