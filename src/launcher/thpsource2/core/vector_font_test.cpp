// The vector-font tracer (core/vector_font.hpp) on synthetic glyphs: each exact at scale 1, and the curve check refusing a curve that moves a pixel.
//
//   opentony_vector_font_test                     the synthetic checks
//   opentony_vector_font_test FNT_DIR OUT_DIR     also every glyph of the 14 traced fonts in FNT_DIR (the player's .FNT files): "N of M exact", one
//                                                 line per glyph in OUT_DIR/glyphs.tsv, and a sheet per font, OUT_DIR/<font>.png (each glyph: 1x original,
//                                                 1x vector, 8x original, 8x vector). A font with hints (INGAME1) is also redrawn (F4): its style,
//                                                 the faithful measure of each glyph and the worst ten, OUT_DIR/<font>_redraw.png (each glyph 6x
//                                                 nearest original above 6x redrawn, also where the measure falls back to exact) and OUT_DIR/<font>_fit.txt (the vertices hints name)
#include "font_redraw.hpp"
#include "font_style.hpp"
#include "medal_redraw.hpp"
#include "paused_redraw.hpp"
#include "vector_font.hpp"

#include <chrono>
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace vf = thpsource2::vector_font;
namespace png = thpsource2::png;
namespace fr = thpsource2::font_redraw;
namespace fs_ = thpsource2::font_style;

namespace {

int g_failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
        ++g_failures;
    }
}
#define CHECK(x) check((x), #x, __LINE__)

// A picture from text: '.' transparent, a digit or letter one colour each
vf::Glyph from_text(const std::vector<std::string>& rows) {
    const int h = static_cast<int>(rows.size()), w = static_cast<int>(rows.front().size());
    std::vector<std::uint16_t> psx;
    for (const auto& row : rows) {
        for (char c : row) {
            psx.push_back(c == '.' ? 0 : static_cast<std::uint16_t>(0x0421 * ((c % 31) + 1) & 0x7fff));
        }
    }
    return vf::trace(w, h, psx);
}

bool same_as_original(const vf::Glyph& g) {
    const png::Image image = vf::rasterise(g, 1, 1);
    for (int y = 0; y < g.height; ++y) {
        for (int x = 0; x < g.width; ++x) {
            const std::uint32_t want = vf::psx_rgba(g.psx[static_cast<std::size_t>(y * g.width + x)]);
            const std::uint8_t* p = image.at(x, y);
            const std::uint32_t got = p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
            if (want != got && !(want == 0 && p[3] == 0)) return false;
        }
    }
    return true;
}

void synthetic() {
    const std::vector<std::vector<std::string>> shapes = {
        {"....", ".11.", ".11.", "...."},                                                     // a square
        {"1111111", "1.....1", "1.....1", "1.....1", "1111111"},                             // a ring
        {"..111..", ".1aaa1.", "1bbbbb1", "1ccccc1", "1ddddd1", ".1eee1.", "..111.."},       // an O with a chrome band
        {"1......", "11.....", ".11....", "..11...", "...11..", "....11.", ".....11"},       // a diagonal stair
        {".1.", ".1.", ".1.", ".1.", ".1."},                                                 // a 1-pixel stem
        {"1.1.1", ".1.1.", "1.1.1"},                                                         // a checkerboard: every vertex shared by two diagonal pixels
    };
    for (const auto& shape : shapes) {
        const vf::Glyph g = from_text(shape);
        std::string why;
        const bool ok = vf::exact(g, &why);
        if (!ok) std::fprintf(stderr, "  %s: %s\n", shape.front().c_str(), why.c_str());
        CHECK(ok);
        CHECK(same_as_original(g));
    }
    const vf::Glyph o = from_text(shapes[2]);
    CHECK(o.layers.size() == 6);
    CHECK(o.layers.front().psx == o.psx[2]);   // the outline colour is the outermost layer
    CHECK(o.curves > 0);
    CHECK(o.banded);
    const vf::Glyph square = from_text(shapes[0]);
    CHECK(square.curves == 0);                  // 2 x 2: four real corners
    const vf::Glyph stair = from_text(shapes[3]);
    CHECK(stair.curves > 0);
    // smooth: drawn larger, a diagonal stair has part-covered pixels along its edge
    const png::Image big = vf::rasterise(stair, 8, 4);
    int partial = 0;
    for (std::size_t i = 3; i < big.rgba.size(); i += 4) partial += big.rgba[i] > 0 && big.rgba[i] < 255;
    CHECK(partial > 0);
    // the curve check: legs of 1.5 keep every pixel centre, legs of 3 pull (-0.5, 0.5) across
    CHECK(vf::curve_keeps_pixels(-1.5, 0, 0, 0, 0, 1.5));
    CHECK(!vf::curve_keeps_pixels(-3, 0, 0, 0, 0, 3));
    // a .FNT: one 3 x 2 glyph (stride 1 unit = 4 pixels), palette 0 transparent, 1 red
    std::vector<std::uint8_t> fnt = {1, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 3, 0, 0, 0};
    fnt.insert(fnt.end(), {0, 0, 31, 0});
    fnt.resize(fnt.size() + 28, 0);
    fnt.insert(fnt.end(), {0x11, 0x00, 0x01, 0x01});
    vf::Font font;
    std::string error;
    CHECK(vf::parse(fnt, "T", font, error));
    CHECK(font.glyphs.size() == 1 && font.glyphs[0].width == 3 && font.glyphs[0].height == 2);
    CHECK(font.glyphs.size() == 1 && font.glyphs[0].psx == (std::vector<std::uint16_t>{31, 31, 0, 31, 0, 31}));
    CHECK(font.glyphs.size() == 1 && vf::exact(font.glyphs[0]));
    fnt.resize(fnt.size() - 3);
    CHECK(!vf::parse(fnt, "T", font, error));
}

// A glyph in a synthetic chrome style: `inside(x, y)` the shape on a 12 x 12 picture; a 1-pixel dark rim, the fill bright on top, darker below
vf::Glyph styled(int index, int w, const std::function<bool(int, int)>& inside) {
    constexpr int h = 12;
    std::vector<std::uint16_t> psx(static_cast<std::size_t>(w * h), 0);
    auto in = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && inside(x, y); };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (!in(x, y)) continue;
            const bool rim = !in(x - 1, y) || !in(x + 1, y) || !in(x, y - 1) || !in(x, y + 1);
            psx[static_cast<std::size_t>(y * w + x)] = rim ? 0x0842 : y < 6 ? 0x7fff : 0x4210;
        }
    }
    vf::Glyph g = vf::trace(w, h, psx);
    g.index = index;
    g.base = h;
    return g;
}

int cubics(const std::vector<fr::Loop>& shape) {
    int n = 0;
    for (const auto& loop : shape)
        for (const auto& p : loop) n += !p.line;
    return n;
}

void redraw_synthetic() {
    vf::Font font;
    font.name = "SYNTH";
    font.glyphs.push_back(styled(0, 12, [](int x, int y) { return x >= 1 && x <= 10 && y >= 1 && y <= 10; }));   // a square
    font.glyphs.push_back(styled(1, 12, [](int x, int y) {                                                     // an O
        const double dx = x + 0.5 - 6, dy = y + 0.5 - 6, r = std::sqrt(dx * dx + dy * dy);
        return r <= 5.6 && r >= 1.6;
    }));
    font.glyphs.push_back(styled(2, 12, [](int x, int y) {                                                     // a slanted I, 4 wide
        const int left = static_cast<int>(std::lround(2 + (11 - y) * 0.25));
        return x >= left && x < left + 4;
    }));
    vf::Font squares;
    squares.glyphs.push_back(font.glyphs[0]);
    const fs_::Style flat = fs_::measure(squares);   // the square alone: a 1-pixel rim all round
    CHECK(flat.cap_rows == 12);
    CHECK(flat.rim_colours == std::vector<std::uint16_t>{0x0842});
    CHECK(std::abs(flat.rim - 1) < 0.01 && std::abs(flat.rim_dx) < 0.01 && std::abs(flat.rim_dy) < 0.01);
    CHECK(flat.stops.size() == 12 && flat.stops[3].r > 250 && flat.stops[8].r < 140);
    fr::Hints hints;
    std::string error;
    CHECK(fr::parse_hints("# a comment\ntol 0.6\nglyph 0 square: round 0.1\n", hints, error));
    CHECK(!fr::parse_hints("glyph 3: bend 0.1\n", hints, error));
    fr::Hints plain;
    const std::string plain_text = "tol 0.6\n";
    const fr::Redraw prepared = fr::prepare(font, &plain_text);
    CHECK(prepared.ok);
    const fs_::Style& style = prepared.style;
    if (std::abs(style.slant + 0.25) >= 0.05) std::fprintf(stderr, "  synthetic slant %.3f\n", style.slant);
    CHECK(std::abs(style.slant + 0.25) < 0.05);   // the I leans left going down
    CHECK(style.rim > 0.5 && style.rim < 1.2);    // fitted to the opaque pixels
    // the square's body (inside its rim): four straight edges meeting at the pixel corners, no curve
    const auto square = fr::fit(font.glyphs[0], style, plain);
    CHECK(square.size() == 1 && square[0].size() == 4 && cubics(square) == 0);
    for (const auto& p : square[0]) CHECK((p.x0 == 2 || p.x0 == 10) && (p.y0 == 2 || p.y0 == 10));
    // a hint rounds its corner 0.1
    fr::Hints round_one;
    CHECK(fr::parse_hints("glyph 0 square: round 0.1\n", round_one, error));
    CHECK(cubics(fr::fit(font.glyphs[0], style, round_one)) == 1);
    // corners round: every corner a fillet, `sharp` keeps one
    fr::Hints all_round, all_but_one;
    CHECK(fr::parse_hints("corners round\n", all_round, error));
    CHECK(!fr::parse_hints("corners soft\n", all_round, error));
    CHECK(fr::parse_hints("corners round\nglyph 0 square: sharp 0.1\n", all_but_one, error));
    CHECK(cubics(fr::fit(font.glyphs[0], style, all_round)) == 4);
    CHECK(cubics(fr::fit(font.glyphs[0], style, all_but_one)) == 3);
    // bowls: a square with its corners cut at 45 degrees (3 pixels) gets round corners, one cubic each; without the hint, straight cuts
    vf::Glyph cut = styled(4, 14, [](int x, int y) { return x >= 1 && x <= 12 && y >= 1 && y <= 10 && x + y >= 5 && (13 - x) + y >= 5 &&
                                                            x + (11 - y) >= 5 && (13 - x) + (11 - y) >= 5; });
    fr::Hints bowls, square_cuts;
    CHECK(!fr::parse_hints("bowls 0\n", bowls, error));
    CHECK(fr::parse_hints("straight 2\nbowls 5\n", bowls, error) && fr::parse_hints("straight 2\n", square_cuts, error));
    CHECK(cubics(fr::fit(cut, style, bowls)) == 4);
    CHECK(cubics(fr::fit(cut, style, square_cuts)) == 0);
    // radius, flat, dent: parsed; a dent bends the square's side (curves where it was a line), radius reaches further along a bowl's edges
    fr::Hints dent, rounder;
    CHECK(!fr::parse_hints("glyph 0: dent 0.1\n", dent, error));
    CHECK(fr::parse_hints("glyph 0 square: dent 0.1 0.6; flat 0.0\n", dent, error));
    CHECK(fr::parse_hints("straight 2\nbowls 5\nglyph 4 cut: radius 1.5\n", rounder, error));
    {   // a dent: the side two straight lines through a vertex moved inside the square's body (2..10)
        const auto dented = fr::fit(font.glyphs[0], style, dent);
        int inside = 0;
        for (const auto& p : dented[0]) inside += p.x0 > 2.2 && p.x0 < 9.8 && p.y0 > 2.2 && p.y0 < 9.8;
        CHECK(dented.size() == 1 && dented[0].size() == 5 && cubics(dented) == 0 && inside == 1);
    }
    const auto wide = fr::fit(cut, style, rounder), narrow = fr::fit(cut, style, bowls);
    double wide_span = 0, narrow_span = 0;
    for (const auto& p : wide[0]) wide_span += p.line ? 0 : std::hypot(p.x3 - p.x0, p.y3 - p.y0);
    for (const auto& p : narrow[0]) narrow_span += p.line ? 0 : std::hypot(p.x3 - p.x0, p.y3 - p.y0);
    CHECK(wide_span > narrow_span + 2);
    // a 1-pixel hole stays a hole (a ring of curves), and grow opens it
    const auto counter = [](int x, int y) { return x >= 1 && x <= 10 && y >= 1 && y <= 10 && !(x == 5 && y == 5); };
    vf::Glyph holed = styled(3, 12, counter);
    for (int y = 4; y <= 6; ++y)   // only the hole's own pixel is rim; its neighbours are fill
        for (int x = 4; x <= 6; ++x)
            if (!(x == 5 && y == 5)) holed.psx[static_cast<std::size_t>(y * 12 + x)] = 0x7fff;
    const auto hole = fr::fit(holed, style, plain);
    CHECK(hole.size() == 2 && !hole[1].empty() && cubics({hole[1]}) == static_cast<int>(hole[1].size()));
    fr::Hints opened;
    CHECK(fr::parse_hints("glyph 3 holed: grow 1 0.5\n", opened, error));
    CHECK(!fr::parse_hints("glyph 3: grow x\n", opened, error));
    const auto grown = fr::fit(holed, style, opened);
    CHECK(grown.size() == 2 && std::abs(grown[1][0].x0 - 5.5) + std::abs(grown[1][0].y0 - 5.5) >
                                   std::abs(hole[1][0].x0 - 5.5) + std::abs(hole[1][0].y0 - 5.5) + 0.4);
    // flats: a flat top that steps down 1 pixel keeps the step (vertices at its two corners); without it the step leans into one line
    vf::Glyph step = styled(5, 14, [](int x, int y) { return x >= 1 && x <= 12 && y >= 1 && y <= 10 && (x < 8 || y >= 2); });
    fr::Hints flats, no_flats;
    CHECK(fr::parse_hints("flats 4\n", flats, error) && !fr::parse_hints("flats 1\n", no_flats, error));
    std::string with_dump, without_dump;
    fr::fit(step, style, flats, &with_dump);
    fr::fit(step, style, plain, &without_dump);
    CHECK(with_dump.find(" 8.0 2.0") != std::string::npos && with_dump.find(" 8.0 3.0") != std::string::npos);
    CHECK(without_dump.find(" 8.0 3.0") == std::string::npos);
    // with round bowls of a large radius nothing leaves the body's rows or the picture's columns
    fr::Hints big_round;
    CHECK(fr::parse_hints("corners round\nbowls 7\nstraight 2\nflats 4\nglyph 4: radius 3\n", big_round, error));
    {
        int top = 99, bottom = 0, left = 99, right = 0;
        for (int y = 0; y < cut.height; ++y)
            for (int x = 0; x < cut.width; ++x) {
                const std::uint16_t c = cut.psx[static_cast<std::size_t>(y * cut.width + x)];
                if (c != 0 && c != 0x0842) top = std::min(top, y), bottom = std::max(bottom, y + 1), left = std::min(left, x), right = std::max(right, x + 1);
            }
        bool kept = true;
        for (const auto& loop : fr::fit(cut, style, big_round))
            for (const auto& p : loop)
                for (double y : {p.y0, p.y1, p.y2, p.y3}) kept = kept && y >= top && y <= bottom;
        for (const auto& loop : fr::fit(cut, style, big_round))
            for (const auto& p : loop)
                for (double x : {p.x0, p.x1, p.x2, p.x3}) kept = kept && x >= 0 && x <= cut.width && left < right;
        CHECK(kept);
    }
    // italic: an upright side beside a slanted one leans at the slant too; stem: a piece at the slant however it was drawn
    vf::Glyph half = styled(6, 12, [](int x, int y) { return x >= static_cast<int>(std::lround(2 + (11 - y) * 0.25)) && x <= 9; });
    fr::Hints italic, stem;
    CHECK(fr::parse_hints("italic\n", italic, error) && fr::parse_hints("glyph 0: stem 0.1\n", stem, error));
    auto at_slant = [&](const std::vector<fr::Loop>& shape) {
        int n = 0;
        for (const auto& p : shape[0]) n += p.line && std::abs(p.y3 - p.y0) > 4 && std::abs((p.x3 - p.x0) / (p.y3 - p.y0) - style.slant) < 1e-9;
        return n;
    };
    CHECK(at_slant(fr::fit(half, style, plain)) == 1 && at_slant(fr::fit(half, style, italic)) == 2);
    CHECK(at_slant(fr::fit(font.glyphs[0], style, plain)) == 0 && at_slant(fr::fit(font.glyphs[0], style, stem)) == 1);
    // notches: a 1-pixel notch in the square's body foot filled (four sides again); straight: vertices dropped, one line across
    vf::Glyph notched = font.glyphs[0];
    notched.index = 7;
    notched.psx[static_cast<std::size_t>(9 * 12 + 5)] = 0x0842;
    fr::Hints fill, across;
    CHECK(fr::parse_hints("glyph 7: notches\n", fill, error) && fr::parse_hints("glyph 0: straight 0.1 0.3\n", across, error));
    CHECK(!fr::parse_hints("glyph 0: straight 0.1\n", across, error));
    CHECK(fr::fit(notched, style, plain)[0].size() > 4 && fr::fit(notched, style, fill)[0].size() == 4);
    fr::Hints across_ok;
    CHECK(fr::parse_hints("glyph 0: straight 0.1 0.3\n", across_ok, error) && fr::fit(font.glyphs[0], style, across_ok)[0].size() == 3);
    // parallel: parsed, and the O's fit unchanged by it (no diagonal edges)
    fr::Hints parallel;
    CHECK(fr::parse_hints("parallel 12\n", parallel, error) && !fr::parse_hints("parallel x\n", parallel, error));
    CHECK(cubics(fr::fit(font.glyphs[1], style, parallel)) == cubics(fr::fit(font.glyphs[1], style, plain)));
    // the O: its outer loop has curves (a bowl, not a polygon)
    const auto o = fr::fit(font.glyphs[1], style, plain);
    CHECK(o.size() == 2 && cubics({o[0]}) >= 4);
    // the I: its upright edges along the slant
    const auto i_shape = fr::fit(font.glyphs[2], style, plain);
    int along = 0;
    for (const auto& p : i_shape[0]) {
        if (p.line && std::abs(p.y3 - p.y0) > 4) along += std::abs((p.x3 - p.x0) / (p.y3 - p.y0) - style.slant) < 1e-9;
    }
    CHECK(along == 2);
    for (const auto& g : font.glyphs) {
        const fr::Faithful f = fr::faithful(fr::fit(g, style, plain), g, style);
        if (!f.pass()) std::fprintf(stderr, "  synthetic %d: iou %.3f colour %.3f\n", g.index, f.iou, f.colour);
        CHECK(f.pass());
    }
    // drawn: the rim dark around the square's body, the fill bright above and dark below, nothing outside the rim
    const png::Image big = fr::render(fr::fit(font.glyphs[0], flat, plain), font.glyphs[0], flat, 4);
    CHECK(big.at(5, 24)[3] == 255 && big.at(5, 24)[0] < 40);
    CHECK(big.at(24, 10)[0] > 240 && big.at(24, 38)[0] < 140);
    CHECK(big.at(2, 2)[3] == 0);
}

void put(png::Image& sheet, const png::Image& part, int x0, int y0) {
    for (int y = 0; y < part.height; ++y) {
        for (int x = 0; x < part.width; ++x) {
            const std::uint8_t* s = part.at(x, y);
            std::uint8_t* d = sheet.at(x0 + x, y0 + y);
            for (int c = 0; c < 3; ++c) d[c] = static_cast<std::uint8_t>((s[c] * s[3] + d[c] * (255 - s[3])) / 255);
        }
    }
}

png::Image nearest(const vf::Glyph& g, int scale) {
    const png::Image one = vf::rasterise(g, 1, 1);
    png::Image out(g.width * scale, g.height * scale);
    for (int y = 0; y < out.height; ++y)
        for (int x = 0; x < out.width; ++x) std::copy_n(one.at(x / scale, y / scale), 4, out.at(x, y));
    return out;
}

// Lines of text as the game sets them (FontTools::draw): each glyph's row `base` on the line, the pen advanced by its width; the original above the
// set's picture (the redraw, or the original where the set draws it exact), a faint line under each at the baseline. The glyph order is the
// 59-glyph fonts' (A-Z, 0-9, ? ! : . ' - % +, the box, /): a character outside it is a space.
void text_sheet(const vf::Font& font, const fr::Redraw& r, const fs::path& out) {
    constexpr int kScale = 4, kGap = 10;
    const std::vector<std::string> lines = {"ABCDEFGHIJKLM", "NOPQRSTUVWXYZ", "0123456789 %+-?!", "NEW PARK  TEST PLAY", "PRE-MADE PARKS",
                                            "BKMXZ WAVE 2X MAXIMUM"};
    auto glyph_of = [](char c) {
        static const std::string order = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789?!:.'-%+";
        const auto at = order.find(c);
        return at == std::string::npos ? -1 : static_cast<int>(at);
    };
    std::map<int, const vf::Glyph*> by_index;
    int base = 0, below = 0;
    for (const vf::Glyph& g : font.glyphs) {
        by_index[g.index] = &g;
        base = std::max(base, g.base);
        below = std::max(below, g.height - g.base);
    }
    auto width_of = [&](const std::string& line) {
        int w = 0;
        for (char c : line) {
            const int gi = glyph_of(c);
            w += gi >= 0 && by_index.count(gi) ? by_index[gi]->width : by_index[0]->width * 3 / 4;
        }
        return w;
    };
    int widest = 0;
    for (const auto& l : lines) widest = std::max(widest, width_of(l));
    const int line_h = (base + below) * kScale;
    png::Image sheet(widest * kScale + 2 * kGap, static_cast<int>(lines.size()) * (2 * line_h + 3 * kGap) + kGap);
    for (std::size_t i = 0; i < sheet.rgba.size(); i += 4) {
        sheet.rgba[i] = sheet.rgba[i + 1] = sheet.rgba[i + 2] = 0x50;
        sheet.rgba[i + 3] = 0xff;
    }
    int y = kGap;
    for (const auto& l : lines) {
        for (int which = 0; which < 2; ++which) {
            const int baseline = y + base * kScale;
            for (int x = kGap; x < sheet.width - kGap; ++x) {
                std::uint8_t* d = sheet.at(x, baseline);
                d[0] = d[1] = d[2] = 0x68;
            }
            int pen = kGap;
            for (char c : l) {
                const int gi = glyph_of(c);
                if (gi < 0 || !by_index.count(gi)) {
                    pen += by_index[0]->width * 3 / 4 * kScale;
                    continue;
                }
                const vf::Glyph& g = *by_index[gi];
                png::Image picture;
                if (which == 0 || !fr::draw(r, g, kScale, picture)) picture = nearest(g, kScale);
                put(sheet, picture, pen, baseline - g.base * kScale);
                pen += g.width * kScale;
            }
            y += line_h + kGap;
        }
        y += kGap;
    }
    std::string error;
    png::write(out / (font.name + "_text.png"), sheet, true, error);
}

// A hinted font redrawn: style, faithful measure per glyph (worst ten), sheet of 6x original above 6x redrawn, the fit's vertices
void redraw_font(const vf::Font& font, const fs::path& out, int cw, int ch) {
    const fr::Redraw r = fr::prepare(font);
    if (!r.ok) {
        std::fprintf(stderr, "%s: %s\n", font.name.c_str(), r.error.c_str());
        ++g_failures;
        return;
    }
    std::printf("%s\n", fs_::describe(r.style).c_str());
    constexpr int kScale = 6, kGap = 8, kPerRow = 8;
    const int cell_w = cw * kScale + kGap, cell_h = 2 * ch * kScale + 3 * kGap;
    const int rows = (static_cast<int>(font.glyphs.size()) + kPerRow - 1) / kPerRow;
    png::Image sheet(cell_w * kPerRow + kGap, cell_h * rows + kGap);
    for (std::size_t i = 0; i < sheet.rgba.size(); i += 4) {
        sheet.rgba[i] = sheet.rgba[i + 1] = sheet.rgba[i + 2] = 0x50;
        sheet.rgba[i + 3] = 0xff;
    }
    std::vector<std::pair<double, std::string>> scores;
    std::ofstream fit_txt(out / (font.name + "_fit.txt"));
    int redrawn = 0;
    for (std::size_t k = 0; k < font.glyphs.size(); ++k) {
        const vf::Glyph& g = font.glyphs[k];
        std::string dump;
        const auto shape = fr::fit(g, r.style, r.hints, &dump);
        fit_txt << "glyph " << g.index << " (" << g.width << " x " << g.height << ")\n" << dump;
        png::Image drawn;
        fr::Faithful f;
        const bool ok = fr::draw(r, g, kScale, drawn, &f);
        redrawn += ok;
        char line[128];
        std::snprintf(line, sizeof line, "%d iou %.3f colour %.3f%s", g.index, f.iou, f.colour, ok ? "" : " EXACT");
        scores.emplace_back(std::min(f.iou, f.colour + 0.1), line);
        fit_txt << "measure " << line << "\n";
        const int x0 = static_cast<int>(k % kPerRow) * cell_w + kGap, y0 = static_cast<int>(k / kPerRow) * cell_h + kGap;
        put(sheet, nearest(g, kScale), x0, y0);
        put(sheet, fr::render(shape, g, r.style, kScale), x0, y0 + ch * kScale + kGap);   // the redraw even where the measure says exact
    }
    std::sort(scores.begin(), scores.end());
    std::printf("%s: %d of %zu redrawn; worst ten:\n", font.name.c_str(), redrawn, font.glyphs.size());
    for (std::size_t i = 0; i < scores.size() && i < 10; ++i) std::printf("  %s\n", scores[i].second.c_str());
    std::string error;
    png::write(out / (font.name + "_redraw.png"), sheet, true, error);
    text_sheet(font, r, out);
}

int fonts(const fs::path& dir, const fs::path& out) {
    fs::create_directories(out);
    std::ofstream tsv(out / "glyphs.tsv");
    tsv << "font\tglyph\twidth\theight\tkey\tlayers\texact\tcurves\tstairs\tfallback\tbanded\n";
    int total = 0, good = 0;
    const char* only = std::getenv("OT_SHEET_FONTS");   // sheet.sh's third argument: "MAINF,INGAME1" draws only those (all take a minute)
    for (const std::string& name : vf::traced_fonts()) {
        if (only != nullptr && *only != 0 && ("," + std::string(only) + ",").find("," + name + ",") == std::string::npos) continue;
        std::ifstream in(dir / (name + ".FNT"), std::ios::binary);
        const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        vf::Font font;
        std::string error;
        if (!vf::parse(bytes, name, font, error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            ++g_failures;
            continue;
        }
        int cw = 0, ch = 0;
        for (const auto& g : font.glyphs) {
            cw = std::max(cw, g.width);
            ch = std::max(ch, g.height);
        }
        constexpr int kScale = 8, kGap = 6, kPerRow = 6;
        const int cell_w = cw * (2 + 2 * kScale) + 5 * kGap, cell_h = ch * kScale + 2 * kGap;
        const int rows = (static_cast<int>(font.glyphs.size()) + kPerRow - 1) / kPerRow;
        png::Image sheet(cell_w * kPerRow, cell_h * rows);
        for (std::size_t i = 0; i < sheet.rgba.size(); i += 4) {
            sheet.rgba[i] = sheet.rgba[i + 1] = sheet.rgba[i + 2] = 0x40;
            sheet.rgba[i + 3] = 0xff;
        }
        int font_good = 0;
        for (std::size_t k = 0; k < font.glyphs.size(); ++k) {
            const vf::Glyph& g = font.glyphs[k];
            std::string why;
            const bool ok = vf::exact(g, &why);
            ++total;
            good += ok;
            font_good += ok;
            if (!ok) std::fprintf(stderr, "%s %d: %s\n", name.c_str(), g.index, why.c_str());
            char key[17];
            std::snprintf(key, sizeof key, "%016llx", static_cast<unsigned long long>(g.key));
            tsv << name << '\t' << g.index << '\t' << g.width << '\t' << g.height << '\t' << key << '\t' << g.layers.size() << '\t' << ok << '\t'
                << g.curves << '\t' << g.stairs << '\t' << g.stair_fallback << '\t' << g.banded << '\n';
            const int x0 = static_cast<int>(k % kPerRow) * cell_w + kGap, y0 = static_cast<int>(k / kPerRow) * cell_h + kGap;
            put(sheet, vf::rasterise(g, 1, 1), x0, y0);
            put(sheet, vf::rasterise(g, 1, 4), x0 + cw + kGap, y0);
            put(sheet, nearest(g, kScale), x0 + 2 * (cw + kGap), y0);
            put(sheet, vf::rasterise(g, kScale, 4), x0 + 2 * (cw + kGap) + cw * kScale + kGap, y0);
        }
        std::string error2;
        png::write(out / (name + ".png"), sheet, false, error2);
        std::printf("%-10s %d of %zu exact\n", name.c_str(), font_good, font.glyphs.size());
        if (!fr::embedded_hints(name).empty()) redraw_font(font, out, cw, ch);
    }
    std::printf("%d of %d exact\n", good, total);
    return good == total ? 0 : 1;
}

}  // namespace

// build, is_current and the stamp on a synthetic .FNT: one 3 x 2 glyph, picture of the padded 4 x 2 texture times the scale, the glyph top left
void build_set() {
    namespace fs = std::filesystem;
    CHECK(vf::scale_for_lines(0) == 5 && vf::scale_for_lines(1080) == 5 && vf::scale_for_lines(1440) == 6 && vf::scale_for_lines(2160) == 9);
    CHECK(vf::scale_for_lines(240) == 2 && vf::scale_for_lines(4320) == 10);
    const fs::path root = fs::temp_directory_path() / "opentony_vector_font_build";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root / "fnt", ec);
    std::vector<std::uint8_t> fnt;
    auto u32 = [&fnt](std::uint32_t v) { for (int i = 0; i < 4; ++i) fnt.push_back(static_cast<std::uint8_t>(v >> (8 * i))); };
    u32(1);
    u32(1); u32(2); u32(0); u32(3);              // stride 1 (4 pixels), 2 rows, width 3
    for (int i = 0; i < 16; ++i) { const std::uint16_t c = i == 0 ? 0 : 0x7fff; fnt.push_back(c & 0xff); fnt.push_back(c >> 8); }
    fnt.insert(fnt.end(), {0x11, 0x01, 0x11, 0x01});   // rows of 1 1 1 0
    {
        std::ofstream out(root / "fnt" / "s2menu1.fnt", std::ios::binary);
        out.write(reinterpret_cast<const char*>(fnt.data()), static_cast<std::streamsize>(fnt.size()));
    }
    const fs::path out = root / "VectorFonts";
    CHECK(!vf::is_current(root / "fnt", out, 3));
    const vf::Result made = vf::build(root / "fnt", out, 3);
    CHECK(made.fonts == 1 && made.written == 1 + 3 && made.failed == 0);   // the glyph and the three medals (no PAUSED.BMP: no PAUSED)
    CHECK(vf::is_current(root / "fnt", out, 3) && !vf::is_current(root / "fnt", out, 4));
    int pictures = 0;
    for (const auto& entry : fs::directory_iterator(out)) {
        if (entry.path().extension() != ".png") continue;
        if (entry.path().stem().string().size() == 16 && (entry.path().stem() == "4f209b003080dd3e" || entry.path().stem() == "011488dd89793e6c" || entry.path().stem() == "87db7d6ba4c5b635" || entry.path().stem() == "c9f4eea8f5631250")) continue;   // the medals (medals())
        ++pictures;
        png::Image image;
        std::string error;
        CHECK(png::read(entry.path(), image, error) && image.width == 12 && image.height == 6);
        CHECK(image.at(1, 1)[3] == 255 && image.at(10, 1)[3] == 0);   // inside the glyph, the padding column
    }
    CHECK(pictures == 1);
    fnt.back() = 0x00;   // other fonts: not current any more
    {
        std::ofstream again(root / "fnt" / "s2menu1.fnt", std::ios::binary);
        again.write(reinterpret_cast<const char*>(fnt.data()), static_cast<std::streamsize>(fnt.size()));
    }
    CHECK(!vf::is_current(root / "fnt", out, 3));
    // a screen's pack with its own copy (other pixels: another key) and a copy equal to the loose file (left out); a font not traced is ignored
    auto pre_entry = [](std::vector<std::uint8_t>& pre, const std::string& name, const std::vector<std::uint8_t>& bytes) {
        pre.insert(pre.end(), name.begin(), name.end());
        pre.push_back(0);
        while (pre.size() % 4 != 0) pre.push_back(0);
        for (int i = 0; i < 4; ++i) pre.push_back(static_cast<std::uint8_t>(bytes.size() >> (8 * i)));
        pre.insert(pre.end(), bytes.begin(), bytes.end());
        while (pre.size() % 4 != 0) pre.push_back(0);
    };
    std::vector<std::uint8_t> copy = fnt;
    copy.back() = 0x11;
    std::vector<std::uint8_t> pre = {3, 0, 0, 0};
    pre_entry(pre, "s2menu1.fnt", copy);
    pre_entry(pre, "S2MENU1.FNT", fnt);
    pre_entry(pre, "goalf.fnt", copy);
    {
        std::ofstream file(root / "fnt" / "panel.pre", std::ios::binary);
        file.write(reinterpret_cast<const char*>(pre.data()), static_cast<std::streamsize>(pre.size()));
    }
    CHECK(!vf::is_current(root / "fnt", out, 3));
    vf::Progress progress;
    const vf::Result both = vf::build(root / "fnt", out, 3, &progress);
    CHECK(both.fonts == 2 && both.written == 2 + 3 && both.failed == 0);
    CHECK(progress.total == 2 && progress.done == 2);
    CHECK(vf::is_current(root / "fnt", out, 3));
    progress.cancel = true;   // the launcher's Skip: no stamp, so the next PLAY makes the set
    CHECK(vf::build(root / "fnt", out, 3, &progress).cancelled && !fs::exists(out / "stamp.txt"));
    progress.cancel = false;
    CHECK(!vf::build(root / "fnt", out, 3, &progress).cancelled && vf::is_current(root / "fnt", out, 3));
    fs::remove_all(root, ec);
}

// Arcade's medals (medal_redraw.hpp): the texture's shape at the scale, clear outside the coin and in the texture's unused right edge, solid at its centre; the
// three differ; MEDALS OUT writes them to look at
void medals() {
    namespace mr = thpsource2::medal_redraw;
    for (const mr::Medal& m : mr::kMedals) {
        const png::Image p = mr::draw(m, 3);
        CHECK(p.width == 192 && p.height == 96);
        CHECK(p.at(0, 0)[3] == 0 && p.at(190, 48)[3] == 0 && p.at(88, 0)[3] > 0 && p.at(88, 48)[3] == 255);
    }
    CHECK(mr::draw(mr::kMedals[0], 1).rgba != mr::draw(mr::kMedals[2], 1).rgba);
    CHECK(mr::kMedals[2].mid[0] < mr::kMedals[0].mid[0] && mr::kMedals[2].mid[1] < mr::kMedals[0].mid[1]);   // bronze darker and browner than gold
}

// the PAUSED title (paused_redraw.hpp): a synthetic 8-bit BMP (a 6 x 4 block of dark body in a light outline, magenta round it) parses, draws at the
// texture's shape, clear in the magenta corners, the body dark and the outline light; a file that is not an 8-bit BMP is refused
std::vector<std::uint8_t> paused_bmp() {
    constexpr int w = 12, h = 8, stride = 12;
    std::vector<std::uint8_t> f(54 + 3 * 4 + stride * h, 0);
    auto put = [&f](std::size_t o, std::uint32_t v, int n) { for (int k = 0; k < n; ++k) f[o + k] = static_cast<std::uint8_t>(v >> (8 * k)); };
    f[0] = 'B', f[1] = 'M';
    put(2, static_cast<std::uint32_t>(f.size()), 4), put(10, 54 + 12, 4), put(14, 40, 4), put(18, w, 4), put(22, h, 4), put(26, 1, 2), put(28, 8, 2), put(46, 3, 4);
    const std::uint8_t pal[3][3] = {{255, 0, 255}, {83, 138, 238}, {0, 0, 34}};   // RGB: clear, outline, body
    for (int c = 0; c < 3; ++c) f[54 + c * 4] = pal[c][2], f[54 + c * 4 + 1] = pal[c][1], f[54 + c * 4 + 2] = pal[c][0];
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const bool outline = x >= 1 && x <= 10 && y >= 1 && y <= 6, body = x >= 3 && x <= 8 && y >= 2 && y <= 5;
            f[54 + 12 + static_cast<std::size_t>(h - 1 - y) * stride + x] = body ? 2 : outline ? 1 : 0;   // rows bottom first
        }
    }
    return f;
}

void paused() {
    namespace pr = thpsource2::paused_redraw;
    pr::Source src;
    CHECK(pr::parse(paused_bmp(), src) && src.width == 12 && src.height == 8 && src.body(4, 3) && !src.body(1, 1) && src.solid(1, 1) && !src.solid(0, 0));
    const png::Image p = pr::draw(src, 2);
    CHECK(p.width == 512 && p.height == 64);
    CHECK(p.at(0, 0)[3] == 0 && p.at(511, 63)[3] == 0);
    const std::uint8_t* centre = p.at(256, 28);   // the body's middle
    CHECK(centre[3] == 255 && centre[0] < 20 && centre[2] < 60);
    const std::uint8_t* rim = p.at(256, 12);      // between the body and the edge, above
    CHECK(rim[3] == 255 && rim[0] > 60 && rim[2] > 200);
    std::vector<std::uint8_t> bad = paused_bmp();
    bad[28] = 24;
    CHECK(!pr::parse(bad, src));
    const png::Image big = pr::draw(src, 9);   // the game refuses a side past 1024: the set's 9x is drawn at 4x
    CHECK(big.width == 1024 && big.height == 128);
}

int main(int argc, char** argv) {
    medals();
    paused();
    if (argc >= 3 && std::string(argv[1]) == "--medals") {
        namespace mr = thpsource2::medal_redraw;
        for (const mr::Medal& m : mr::kMedals) {
            std::string error;
            png::write(std::filesystem::path(argv[2]) / ("medal" + std::to_string(m.digit) + ".png"), mr::draw(m, 8), true, error);
        }
        std::string error;
        thpsource2::paused_redraw::Source src;
        if (argc >= 4 && thpsource2::paused_redraw::load(argv[3], src)) {   // --medals OUT [PAUSED.BMP]
            png::write(std::filesystem::path(argv[2]) / "paused.png", thpsource2::paused_redraw::draw(src, 8), true, error);
        }
        return g_failures ? 1 : 0;
    }
    synthetic();
    redraw_synthetic();
    build_set();
    int result = 0;
    if (argc >= 5 && std::string(argv[1]) == "--build") {   // the launcher's set from real fonts: --build FNT_DIR OUT SCALE
        const auto start = std::chrono::steady_clock::now();
        const vf::Result made = vf::build(argv[2], argv[3], std::atoi(argv[4]));
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        std::printf("fonts %d, written %d, redrawn %d, skipped %d, failed %d %s, %.1f s\n", made.fonts, made.written, made.redrawn, made.skipped,
                    made.failed, made.error.c_str(), seconds);
    } else if (argc >= 3) {
        result = fonts(argv[1], argv[2]);
    }
    if (g_failures) {
        std::fprintf(stderr, "%d failures\n", g_failures);
        return 1;
    }
    std::printf("vector font: ok\n");
    return result;
}
