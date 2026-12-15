// The vector-font tracer (core/vector_font.hpp) on synthetic glyphs: each exact at scale 1, and the curve check refusing a curve that moves a pixel.
//
//   opentony_vector_font_test                     the synthetic checks
//   opentony_vector_font_test FNT_DIR OUT_DIR     also every glyph of the 14 traced fonts in FNT_DIR (the player's .FNT files): "N of M exact", one
//                                                 line per glyph in OUT_DIR/glyphs.tsv, and a sheet per font, OUT_DIR/<font>.png (each glyph: 1x original,
//                                                 1x vector, 8x original, 8x vector)
#include "vector_font.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace vf = thpsource2::vector_font;
namespace png = thpsource2::png;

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

int fonts(const fs::path& dir, const fs::path& out) {
    fs::create_directories(out);
    std::ofstream tsv(out / "glyphs.tsv");
    tsv << "font\tglyph\twidth\theight\tkey\tlayers\texact\tcurves\tstairs\tfallback\tbanded\n";
    int total = 0, good = 0;
    for (const std::string& name : vf::traced_fonts()) {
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
        std::ofstream out(root / "fnt" / "time.fnt", std::ios::binary);
        out.write(reinterpret_cast<const char*>(fnt.data()), static_cast<std::streamsize>(fnt.size()));
    }
    const fs::path out = root / "VectorFonts";
    CHECK(!vf::is_current(root / "fnt", out, 3));
    const vf::Result made = vf::build(root / "fnt", out, 3);
    CHECK(made.fonts == 1 && made.written == 1 && made.failed == 0);
    CHECK(vf::is_current(root / "fnt", out, 3) && !vf::is_current(root / "fnt", out, 4));
    int pictures = 0;
    for (const auto& entry : fs::directory_iterator(out)) {
        if (entry.path().extension() != ".png") continue;
        ++pictures;
        png::Image image;
        std::string error;
        CHECK(png::read(entry.path(), image, error) && image.width == 12 && image.height == 6);
        CHECK(image.at(1, 1)[3] == 255 && image.at(10, 1)[3] == 0);   // inside the glyph, the padding column
    }
    CHECK(pictures == 1);
    fnt.back() = 0x00;   // other fonts: not current any more
    {
        std::ofstream again(root / "fnt" / "time.fnt", std::ios::binary);
        again.write(reinterpret_cast<const char*>(fnt.data()), static_cast<std::streamsize>(fnt.size()));
    }
    CHECK(!vf::is_current(root / "fnt", out, 3));
    fs::remove_all(root, ec);
}

int main(int argc, char** argv) {
    synthetic();
    build_set();
    int result = 0;
    if (argc >= 3) result = fonts(argv[1], argv[2]);
    if (g_failures) {
        std::fprintf(stderr, "%d failures\n", g_failures);
        return 1;
    }
    std::printf("vector font: ok\n");
    return result;
}
