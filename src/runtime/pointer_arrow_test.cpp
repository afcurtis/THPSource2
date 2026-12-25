// The menus' arrow drawn from its shape (pointer_arrow.hpp): at the bitmap's own size it is the bitmap's picture, larger it is the same shape with smooth edges.
// opentony_pointer_arrow_test --write OUT.ppm SCALE [GREY]: the picture on a grey ground.
#include "pointer_arrow.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace opentony::runtime;

namespace {

int g_failed = 0;
void expect(bool ok, const char* what, double value) {
    if (!ok) {
        ++g_failed;
        std::printf("FAILED: %s (%.3f)\n", what, value);
    }
}
std::uint32_t part(std::uint32_t pixel, int shift) { return (pixel >> shift) & 0xffu; }

}  // namespace

int main(int argc, char** argv) {
    if (argc > 3 && std::strcmp(argv[1], "--write") == 0) {
        const double scale = std::atof(argv[3]);
        const std::uint32_t grey = argc > 4 ? static_cast<std::uint32_t>(std::atoi(argv[4])) : 120;
        const auto w = static_cast<std::int32_t>(pointer_arrow::kWidth * scale + 0.5), h = static_cast<std::int32_t>(pointer_arrow::kHeight * scale + 0.5);
        std::FILE* file = std::fopen(argv[2], "wb");
        if (file == nullptr) {
            return 1;
        }
        std::fprintf(file, "P6 %d %d 255\n", w, h);
        for (const std::uint32_t p : pointer_arrow::draw(w, h)) {
            for (const int shift : {16, 8, 0}) {
                std::fputc(static_cast<int>((part(p, shift) * part(p, 24) + grey * (255 - part(p, 24))) / 255), file);
            }
        }
        std::fclose(file);
        return 0;
    }
    const auto at = [](const std::vector<std::uint32_t>& p, int width, int x, int y) { return p[static_cast<std::size_t>(y * width + x)]; };
    for (const int scale : {1, 2, 4, 5}) {
        const int w = 30 * scale, h = 26 * scale;
        const std::vector<std::uint32_t> p = pointer_arrow::draw(w, h);
        std::size_t covered = 0, soft = 0;
        for (const std::uint32_t v : p) {
            covered += part(v, 24) >= 128 ? 1 : 0;
            soft += part(v, 24) > 0 && part(v, 24) < 255 ? 1 : 0;
        }
        const double share = static_cast<double>(covered) / static_cast<double>(w * h);
        expect(share > 0.60 && share < 0.67, "it covers what the bitmap covers (490 of 780)", share);
        expect(soft > static_cast<std::size_t>(20 * scale), "its edge is smooth", static_cast<double>(soft));
        expect(part(at(p, w, 0, 0), 24) > 128, "the hot spot is its tip", part(at(p, w, 0, 0), 24));
        expect(part(at(p, w, w - 1, 0), 24) == 0 && part(at(p, w, 0, h - 1), 24) == 0, "nothing in the empty corners", 0);
        expect(at(p, w, 13 * scale, 10 * scale) == 0xffa13b00u, "the body is the bitmap's rust", at(p, w, 13 * scale, 10 * scale));
    }
    expect(!pointer_arrow::is_retail(std::vector<std::uint32_t>(780, 0xff000000u), 30, 26), "a mod's picture is its own", 0);
    std::printf("pointer arrow: %s\n", g_failed == 0 ? "ok" : "FAILED");
    return g_failed == 0 ? 0 : 1;
}
