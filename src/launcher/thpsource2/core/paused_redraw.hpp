// The pause menu's "PAUSED" title redrawn (the person, 2026-12-19): the game's own PAUSED.BMP (130 x 18, 8-bit, beside the fonts in the player's unpacked
// data) traced smooth at the vector-font set's scale and written into that set (Data\VectorFonts, vector_font::build) beside the medals (medal_redraw.hpp), so
// "Vector fonts" off brings the game's own picture back. The letters keep the picture's shapes and colours (the person: a designed lettering "looks nothing
// alike"): the outline (the light blues) and the letters' dark body are two masks, each a Gaussian-weighted field over the source pixels cut at one half,
// so the stairs round off; the colours are the same field over each mask's own pixels, so the shading stays where the artist put it.
//
// The game uploads it as a 256 x 32 cutout texture (the test install's texture dump, 2026-12-19; magenta, palette index 0, is clear), the bitmap stretched over
// the whole texture; the key below is that texture's.
#pragma once

#include "png.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace thpsource2::paused_redraw {

inline constexpr std::uint64_t kKey = 0xc9f4eea8f5631250ull;
inline constexpr const char* kFile = "PAUSED.BMP";
constexpr int kTextureWidth = 256, kTextureHeight = 32;
constexpr double kSolidSigma = 0.7, kBodySigma = 0.6, kColourSigma = 0.7;   // source pixels

struct Source {
    int width = 0, height = 0;
    std::vector<std::uint8_t> index;                    // rows top first
    std::vector<std::array<std::uint8_t, 3>> palette;   // RGB
    bool solid(int x, int y) const { return index[static_cast<std::size_t>(y * width + x)] != 0; }
    // the letters' body: the dark blues (the outline's light blues all have some red)
    bool body(int x, int y) const {
        const std::uint8_t i = index[static_cast<std::size_t>(y * width + x)];
        return i != 0 && i < palette.size() && palette[i][0] < 10;
    }
};

// an uncompressed 8-bit BMP; false for anything else
inline bool parse(const std::vector<std::uint8_t>& f, Source& out) {
    auto u16 = [&f](std::size_t o) { return static_cast<std::uint32_t>(f[o] | f[o + 1] << 8); };
    auto u32 = [&f](std::size_t o) { return static_cast<std::uint32_t>(f[o] | f[o + 1] << 8 | f[o + 2] << 16 | static_cast<std::uint32_t>(f[o + 3]) << 24); };
    if (f.size() < 54 || f[0] != 'B' || f[1] != 'M') return false;
    const std::uint32_t bits = u32(10), header = u32(14), compression = u32(30);
    const auto width = static_cast<std::int32_t>(u32(18)), height = static_cast<std::int32_t>(u32(22));
    if (u16(28) != 8 || compression != 0 || width <= 0 || width > 4096 || height == 0 || std::abs(height) > 4096) return false;
    std::uint32_t colours = u32(46);
    if (colours == 0 || colours > 256) colours = 256;
    const std::size_t pal = 14 + header, stride = (static_cast<std::size_t>(width) + 3) & ~std::size_t{3};
    const int rows = std::abs(height);
    if (pal + colours * 4 > f.size() || bits + stride * static_cast<std::size_t>(rows) > f.size()) return false;
    out.width = width, out.height = rows;
    out.palette.assign(colours, {0, 0, 0});
    for (std::uint32_t c = 0; c < colours; ++c) out.palette[c] = {f[pal + c * 4 + 2], f[pal + c * 4 + 1], f[pal + c * 4]};
    out.index.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(rows), 0);
    for (int y = 0; y < rows; ++y) {
        const std::size_t row = bits + stride * static_cast<std::size_t>(height > 0 ? rows - 1 - y : y);
        std::copy_n(f.begin() + static_cast<std::ptrdiff_t>(row), width, out.index.begin() + static_cast<std::ptrdiff_t>(y) * width);
    }
    return true;
}

inline bool load(const std::filesystem::path& path, Source& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return parse(bytes, out);
}

// the Gaussian-weighted share of `in` pixels at (x, y) (source pixels), and the mean colour of those pixels
template <typename In>
double field(const Source& s, double x, double y, double sigma, In in, std::array<double, 3>* colour = nullptr) {
    const int r = static_cast<int>(std::ceil(3.0 * sigma));
    const int cx = static_cast<int>(std::floor(x)), cy = static_cast<int>(std::floor(y));
    double wx[16], wy[16];   // the weight is separable: exp(-dx^2/2s^2) * exp(-dy^2/2s^2)
    for (int k = 0; k <= 2 * r && k < 16; ++k) {
        const double dx = cx - r + k + 0.5 - x, dy = cy - r + k + 0.5 - y;
        wx[k] = std::exp(-dx * dx / (2.0 * sigma * sigma)), wy[k] = std::exp(-dy * dy / (2.0 * sigma * sigma));
    }
    double all = 0, hit = 0, rgb[3] = {0, 0, 0};
    for (int j = cy - r; j <= cy + r; ++j) {
        for (int i = cx - r; i <= cx + r; ++i) {
            const double w = wx[i - cx + r] * wy[j - cy + r];
            all += w;
            if (i < 0 || j < 0 || i >= s.width || j >= s.height || !in(i, j)) continue;   // outside the picture: clear
            hit += w;
            const auto& p = s.palette[s.index[static_cast<std::size_t>(j * s.width + i)]];
            rgb[0] += w * p[0], rgb[1] += w * p[1], rgb[2] += w * p[2];
        }
    }
    if (colour != nullptr && hit > 0) *colour = {rgb[0] / hit, rgb[1] / hit, rgb[2] / hit};
    return all > 0 ? hit / all : 0.0;
}

// one sample at (x, y), source pixels: false where clear
inline bool sample(const Source& s, double x, double y, std::array<double, 3>& rgb) {
    if (field(s, x, y, kSolidSigma, [&s](int i, int j) { return s.solid(i, j); }) < 0.5) return false;
    std::array<double, 3> body{}, rim{};
    const bool inside = field(s, x, y, kBodySigma, [&s](int i, int j) { return s.body(i, j); }) >= 0.5;
    if (inside) {
        field(s, x, y, kColourSigma, [&s](int i, int j) { return s.body(i, j); }, &body);
        rgb = body;
    } else if (field(s, x, y, kColourSigma + 0.3, [&s](int i, int j) { return s.solid(i, j) && !s.body(i, j); }, &rim) > 0.0) {
        rgb = rim;
    } else {
        field(s, x, y, kColourSigma + 0.3, [&s](int i, int j) { return s.solid(i, j); }, &rgb);
    }
    return true;
}

// The game refuses a pack picture with a side past 1024 (kPackMaxSide, src/hal/sdl/sdl_video_gl.cpp): the title at the set's 9x (2304 wide, a 2160-line
// screen) was dropped and the game's own drawn (the person's play, 2026-12-19). 4x (1024 x 128) is still more than the title's 730 pixels on such a screen.
inline constexpr int kMaxSide = 1024;
inline int scale_for(int scale) { return std::clamp(scale, 1, kMaxSide / kTextureWidth); }

// the title's picture: the texture's shape at `scale`, at most kMaxSide wide (256 x 32 x scale_for(scale)), 4 x 4 samples a texel
inline png::Image draw(const Source& s, int scale) {
    scale = scale_for(scale);
    png::Image out(kTextureWidth * scale, kTextureHeight * scale);
    if (s.width == 0 || s.height == 0) return out;
    constexpr int kSamples = 4;
    // PAUSED.BMP's P and D run into its first and last columns (the game's own title is cut flat there): a clear margin each side lets the outline
    // close round them (the person's play, 2026-12-19: "end of D is cut off"), the title 3% narrower
    constexpr double kPad = 2.0;   // source pixels
    const double sx = (s.width + 2.0 * kPad) / kTextureWidth, sy = static_cast<double>(s.height) / kTextureHeight;
    for (int py = 0; py < out.height; ++py) {
        for (int px = 0; px < out.width; ++px) {
            double sum[3] = {0, 0, 0};
            int in = 0;
            for (int j = 0; j < kSamples; ++j) {
                for (int i = 0; i < kSamples; ++i) {
                    const double u = (px + (i + 0.5) / kSamples) / scale * sx - kPad, v = (py + (j + 0.5) / kSamples) / scale * sy;
                    std::array<double, 3> rgb{};
                    if (sample(s, u, v, rgb)) {
                        sum[0] += rgb[0], sum[1] += rgb[1], sum[2] += rgb[2];
                        ++in;
                    }
                }
            }
            if (in > 0) {
                std::uint8_t* p = out.at(px, py);
                for (int c = 0; c < 3; ++c) p[c] = static_cast<std::uint8_t>(std::lround(std::clamp(sum[c] / in, 0.0, 255.0)));
                p[3] = static_cast<std::uint8_t>(std::lround(255.0 * in / (kSamples * kSamples)));
            }
        }
    }
    return out;
}

}  // namespace thpsource2::paused_redraw
