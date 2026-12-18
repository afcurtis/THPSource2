// Arcade COMPETITION's medals redrawn (the person, 2026-12-18): S2MEDAL1..3.BMP (gold "1", silver "2", bronze "3") drawn smooth at the vector-font set's scale and
// written into that set (Data\VectorFonts, vector_font::build), so "Vector fonts" off brings the game's own pictures back. Bronze is browner than the game's (the
// person: the original read close to gold). Header-only: vector_font.cpp includes it, opentony_vector_font_test checks it.
//
// The game uploads each BMP as a 64 x 32 ARGB1555 texture, the coin filling 59 x 32 of it (left-top), keyed below (the texture dump of the Competition list,
// build/medaldump, 2026-12-18; the PC disc's bitmaps, the same in every copy). The list draws it 33 x 21 in layout units, so the coin is drawn in those units
// (an ellipse 33 x 21) and stretched to the texture: the number keeps its shape on screen.
#pragma once

#include "png.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace thpsource2::medal_redraw {

struct Medal {
    std::uint64_t key;
    int digit;
    std::array<std::uint8_t, 3> dark, mid, light;
};
// gold, silver, bronze (keys of the game's own textures)
inline constexpr std::array<Medal, 3> kMedals = {{
    {0x4f209b003080dd3eull, 1, {110, 70, 18}, {214, 160, 52}, {255, 236, 150}},
    {0x011488dd89793e6cull, 2, {62, 68, 82}, {158, 166, 182}, {240, 244, 252}},
    {0x87db7d6ba4c5b635ull, 3, {62, 32, 14}, {140, 82, 42}, {214, 150, 100}},
}};
constexpr int kTextureWidth = 64, kTextureHeight = 32;
constexpr double kCoinWidth = 59.0, kCoinHeight = 32.0;   // texels the coin fills
constexpr double kScreenWidth = 33.0, kScreenHeight = 21.0;   // layout units it is drawn at

// a circular arc in the 0..1 box (y down, angles in degrees, -90 the top), as points
inline std::vector<std::array<double, 2>> arc(double cx, double cy, double rx, double ry, double from, double to) {
    std::vector<std::array<double, 2>> out;
    constexpr int kSteps = 24;
    for (int k = 0; k <= kSteps; ++k) {
        const double a = (from + (to - from) * k / kSteps) * 3.14159265358979 / 180.0;
        out.push_back({cx + rx * std::cos(a), cy + ry * std::sin(a)});
    }
    return out;
}
// the digit's strokes in a 0..1 box (y down)
inline const std::vector<std::vector<std::array<double, 2>>>& strokes(int digit) {
    static const std::vector<std::vector<std::array<double, 2>>> one = {{{0.24, 0.22}, {0.56, 0.04}, {0.56, 0.96}}, {{0.24, 0.96}, {0.88, 0.96}}};
    static const std::vector<std::vector<std::array<double, 2>>> two = [] {
        auto top = arc(0.50, 0.30, 0.36, 0.27, -180.0, 30.0);   // the bowl, from the left round the top
        top.push_back({0.12, 0.96});                             // the diagonal
        top.push_back({0.88, 0.96});                             // the base
        return std::vector<std::vector<std::array<double, 2>>>{top};
    }();
    static const std::vector<std::vector<std::array<double, 2>>> three = {arc(0.48, 0.27, 0.33, 0.24, -160.0, 90.0),
                                                                           arc(0.48, 0.73, 0.37, 0.25, -90.0, 160.0)};
    return digit == 1 ? one : digit == 2 ? two : three;
}

inline double segment_distance(double px, double py, double ax, double ay, double bx, double by) {
    const double dx = bx - ax, dy = by - ay;
    const double t = std::clamp(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
    return std::hypot(px - (ax + t * dx), py - (ay + t * dy));
}

// is (x, y), layout units, on the digit's strokes (box h tall, centred on the coin), widened by `grow`
inline bool on_digit(int digit, double x, double y, double grow) {
    constexpr double kHeight = 11.0, kWidth = 7.4, kStroke = 2.3;
    const double left = (kScreenWidth - kWidth) / 2.0, top = (kScreenHeight - kHeight) / 2.0;
    for (const auto& line : strokes(digit)) {
        for (std::size_t k = 1; k < line.size(); ++k) {
            const double d = segment_distance(x, y, left + line[k - 1][0] * kWidth, top + line[k - 1][1] * kHeight, left + line[k][0] * kWidth,
                                              top + line[k][1] * kHeight);
            if (d <= kStroke / 2.0 + grow) {
                return true;
            }
        }
    }
    return false;
}

// the metal's colour at a shade 0 (dark) .. 1 (light)
inline std::array<double, 3> metal(const Medal& m, double t) {
    t = std::clamp(t, 0.0, 1.0);
    std::array<double, 3> out{};
    for (int c = 0; c < 3; ++c) {
        out[c] = t < 0.5 ? m.dark[c] + (m.mid[c] - m.dark[c]) * (t / 0.5) : m.mid[c] + (m.light[c] - m.mid[c]) * ((t - 0.5) / 0.5);
    }
    return out;
}

// one sample in layout units: false outside the coin
inline bool sample(const Medal& m, double x, double y, std::array<double, 3>& rgb) {
    const double nx = (x - kScreenWidth / 2.0) / (kScreenWidth / 2.0), ny = (y - kScreenHeight / 2.0) / (kScreenHeight / 2.0);
    const double r = std::sqrt(nx * nx + ny * ny);
    if (r > 1.0) {
        return false;
    }
    double t;
    if (r > 0.94) {
        t = 0.06;                                 // the dark outline
    } else if (r > 0.80) {
        t = 0.55 - 0.42 * ny + 0.08 * (0.87 - r) / 0.07;   // the rim: lit from above
    } else if (r > 0.75) {
        t = 0.18;                                 // the groove inside the rim
    } else {
        t = 0.62 + 0.22 * ny + 0.08 * nx;         // the face: dished, so lit from below
        if (on_digit(m.digit, x, y, 0.0)) {
            t = 0.78 - 0.30 * ny;                 // the raised number, lit from above
        } else if (on_digit(m.digit, x - 0.55, y - 0.55, 0.0)) {
            t = 0.12;                             // its shadow, down and right
        } else if (on_digit(m.digit, x + 0.45, y + 0.45, 0.0)) {
            t = 0.98;                             // its highlight, up and left
        }
    }
    rgb = metal(m, t);
    return true;
}

// the medal's picture: the texture's shape at `scale` (64 x 32 x scale), 4 x 4 samples a texel
inline png::Image draw(const Medal& m, int scale) {
    png::Image out(kTextureWidth * scale, kTextureHeight * scale);
    constexpr int kSamples = 4;
    const double sx = kScreenWidth / kCoinWidth, sy = kScreenHeight / kCoinHeight;
    for (int py = 0; py < out.height; ++py) {
        for (int px = 0; px < out.width; ++px) {
            double sum[3] = {0, 0, 0};
            int in = 0;
            for (int j = 0; j < kSamples; ++j) {
                for (int i = 0; i < kSamples; ++i) {
                    const double u = (px + (i + 0.5) / kSamples) / scale, v = (py + (j + 0.5) / kSamples) / scale;
                    std::array<double, 3> rgb{};
                    if (u < kCoinWidth && sample(m, u * sx, v * sy, rgb)) {
                        sum[0] += rgb[0];
                        sum[1] += rgb[1];
                        sum[2] += rgb[2];
                        ++in;
                    }
                }
            }
            if (in > 0) {
                std::uint8_t* p = out.at(px, py);
                for (int c = 0; c < 3; ++c) {
                    p[c] = static_cast<std::uint8_t>(std::lround(sum[c] / in));
                }
                p[3] = static_cast<std::uint8_t>(std::lround(255.0 * in / (kSamples * kSamples)));
            }
        }
    }
    return out;
}

}  // namespace thpsource2::medal_redraw
