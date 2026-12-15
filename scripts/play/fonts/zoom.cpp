// zoom FNT OUT.png INDEX...: a hinted font's glyphs at 24x for writing hints (plans fonts.md F4b; built and run by zoom.sh): the original
// pixels (body light, rim dark, a grid), the fitted outline (lines red, curves yellow, piece starts white), the simplified vertices the hints
// name (edge starts blue, others cyan), beside the redraw at 24x. The vertices and edge angles print as in <FONT>_fit.txt.
#include "font_redraw.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
namespace vf = thpsource2::vector_font; namespace fr = thpsource2::font_redraw; namespace fs_ = thpsource2::font_style;
namespace png = thpsource2::png;
constexpr int Z = 24;
void dot(png::Image& im, double x, double y, int r, std::uint8_t R, std::uint8_t G, std::uint8_t B) {
    for (int dy = -r; dy <= r; ++dy) for (int dx = -r; dx <= r; ++dx) {
        int px = (int)std::lround(x) + dx, py = (int)std::lround(y) + dy;
        if (px < 0 || py < 0 || px >= im.width || py >= im.height) continue;
        auto* p = im.at(px, py); p[0] = R; p[1] = G; p[2] = B; p[3] = 255; }
}
int main(int argc, char** argv) {
    std::ifstream in(argv[1], std::ios::binary);
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
    vf::Font font; std::string err;
    std::string name = std::filesystem::path(argv[1]).stem().string();
    for (char& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (!vf::parse(bytes, name, font, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    const fr::Redraw r = fr::prepare(font);
    if (!r.ok) { std::fprintf(stderr, "%s: no hints (%s)\n", name.c_str(), r.error.c_str()); return 1; }
    std::vector<const vf::Glyph*> gs;
    for (int a = 3; a < argc; ++a) for (auto& g : font.glyphs) if (g.index == std::atoi(argv[a])) gs.push_back(&g);
    int W = 0, H = 0;
    for (auto* g : gs) W += 2 * g->width * Z + 3 * Z, H = std::max(H, g->height * Z + 2 * Z);
    png::Image im(W, H);
    for (std::size_t i = 0; i < im.rgba.size(); i += 4) im.rgba[i] = im.rgba[i + 1] = im.rgba[i + 2] = 0x40, im.rgba[i + 3] = 255;
    int ox = Z;
    for (auto* g : gs) {
        const int oy = Z;
        for (int y = 0; y < g->height; ++y) for (int x = 0; x < g->width; ++x) {
            auto c = g->psx[y * g->width + x];
            std::uint8_t v = !c ? 0x40 : fs_::is_rim(r.style, c) ? 0x60 : 0x90;
            for (int sy = 0; sy < Z; ++sy) for (int sx = 0; sx < Z; ++sx) {
                auto* p = im.at(ox + x * Z + sx, oy + y * Z + sy);
                std::uint8_t w = (sx == 0 || sy == 0) ? (std::uint8_t)(v - 0x10) : v;
                p[0] = p[1] = p[2] = w; }
        }
        std::string dump;
        const auto shape = fr::fit(*g, r.style, r.hints, &dump);
        for (auto& l : shape) for (auto& p : l) {
            for (int i = 0; i <= 200; ++i) { double t = i / 200.0, u = 1 - t;
                double x = p.x0*u*u*u + 3*p.x1*u*u*t + 3*p.x2*u*t*t + p.x3*t*t*t, y = p.y0*u*u*u + 3*p.y1*u*u*t + 3*p.y2*u*t*t + p.y3*t*t*t;
                dot(im, ox + x * Z, oy + y * Z, 1, p.line ? 255 : 255, p.line ? 40 : 200, 40); }
            dot(im, ox + p.x0 * Z, oy + p.y0 * Z, 2, 255, 255, 255);
        }
        std::istringstream ds(dump); std::string line;
        while (std::getline(ds, line)) { double x, y; char lv[32]; char e[16] = "";
            if (std::sscanf(line.c_str(), " %31s %lf %lf %15s", lv, &x, &y, e) >= 3) dot(im, ox + x * Z, oy + y * Z, 4, std::strcmp(e, "edge") == 0 ? 60 : 0, std::strcmp(e,"edge")==0 ? 120 : 220, 255); }
        const png::Image red = fr::render(shape, *g, r.style, Z, 4);
        const int rx = ox + g->width * Z + Z;
        for (int y = 0; y < red.height; ++y) for (int x = 0; x < red.width; ++x) {
            const auto* s = red.at(x, y); auto* d = im.at(rx + x, oy + y); double a = s[3] / 255.0;
            for (int k = 0; k < 3; ++k) d[k] = (std::uint8_t)std::lround(s[k] * a + d[k] * (1 - a)); }
        std::printf("glyph %d\n%s", g->index, dump.c_str());
        ox += 2 * g->width * Z + 3 * Z;
    }
    png::write(argv[2], im, true, err);
}
