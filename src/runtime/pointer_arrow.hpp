// The menus' arrow (newbmp/mcursor.bmp, 30 x 26, a hard edge of whole pixels) as a shape, drawn at any size with smooth edges: the desktop pointer's picture (standalone_platform.cpp).
// Engine-free. The corners, widths and colours were fitted to the bitmap by least squares (a black border, a gold rim lit from the top, a rust body shaded towards its lower edges).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace opentony::runtime::pointer_arrow {

inline constexpr std::int32_t kWidth = 30, kHeight = 26;

// The retail bitmap's own pixels (0xAARRGGBB, top down, its magenta 0): a mod's picture is not redrawn
inline std::uint64_t key(const std::vector<std::uint32_t>& pixels) {
    std::uint64_t h = 0xcbf29ce484222325u;
    for (const std::uint32_t p : pixels) {
        h = (h ^ p) * 0x100000001b3u;
    }
    return h;
}
inline constexpr std::uint64_t kRetailKey = 0x4b0b5ed247bc8086u;
inline bool is_retail(const std::vector<std::uint32_t>& pixels, std::int32_t width, std::int32_t height) { return width == kWidth && height == kHeight && key(pixels) == kRetailKey; }

// The arrow in width x height pixels, 0xAARRGGBB top down, the colour not multiplied by the alpha
inline std::vector<std::uint32_t> draw(std::int32_t width, std::int32_t height) {
    constexpr int kCorners = 7, kFine = 5;
    struct Colour {
        double r, g, b;
    };
    static constexpr double kAt[kCorners][2] = {{0.06, 0.5}, {20.84, 3.17}, {18.66, 7.76}, {28.32, 15.99}, {21.17, 24.2}, {10.79, 16.25}, {6.93, 20.5}};   // the rim's outer edge
    static constexpr double kBorder = 1.49, kRim = 1.51, kShade = 2.15, kBorderX = -0.09, kBorderY = 0.22;
    static constexpr Colour kBlack{11, 9, 9}, kBody{161, 59, 0};
    static constexpr Colour kGold[kCorners] = {{232, 163, 69}, {236, 170, 73}, {243, 171, 71}, {239, 158, 56}, {160, 108, 43}, {253, 178, 77}, {213, 141, 52}};    // by edge, from its first corner on
    static constexpr Colour kInner[kCorners] = {{239, 162, 90}, {190, 101, 15}, {172, 71, 8}, {162, 56, 0}, {49, 8, 0}, {156, 78, 14}, {100, 30, 0}};             // the body beside the edge's rim
    double away[kCorners];
    // the distances to the edges; whether the point is inside them
    const auto measure = [&away](double x, double y) {
        bool inside = false;
        for (int i = 0; i < kCorners; ++i) {
            const double *a = kAt[i], *b = kAt[(i + 1) % kCorners];
            const double ex = b[0] - a[0], ey = b[1] - a[1];
            const double t = std::clamp(((x - a[0]) * ex + (y - a[1]) * ey) / (ex * ex + ey * ey), 0.0, 1.0);
            away[i] = std::hypot(x - a[0] - t * ex, y - a[1] - t * ey);
            if ((a[1] > y) != (b[1] > y) && x < a[0] + (y - a[1]) * ex / ey) {
                inside = !inside;
            }
        }
        return inside;
    };
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    for (std::int32_t row = 0; row < height; ++row) {
        for (std::int32_t column = 0; column < width; ++column) {
            Colour sum{0, 0, 0};
            int covered = 0;
            for (int k = 0; k < kFine * kFine; ++k) {
                const double x = (column + (k % kFine + 0.5) / kFine) * kWidth / width, y = (row + (k / kFine + 0.5) / kFine) * kHeight / height;
                Colour c = kBlack;
                if (measure(x, y)) {
                    const int nearest = static_cast<int>(std::min_element(away, away + kCorners) - away);
                    if (away[nearest] < kRim) {
                        c = kGold[nearest];
                    } else {
                        double weight[kCorners], total = 0.0;
                        for (int i = 0; i < kCorners; ++i) {
                            weight[i] = std::clamp(1.0 - (away[i] - kRim) / kShade, 0.0, 1.0);
                            total += weight[i];
                        }
                        const double most = std::max(total, 1.0), rest = 1.0 - total / most;
                        c = {kBody.r * rest, kBody.g * rest, kBody.b * rest};
                        for (int i = 0; i < kCorners; ++i) {
                            const double w = weight[i] / most;
                            c = {c.r + kInner[i].r * w, c.g + kInner[i].g * w, c.b + kInner[i].b * w};
                        }
                    }
                } else if (!measure(x - kBorderX, y - kBorderY) && *std::min_element(away, away + kCorners) >= kBorder) {
                    continue;
                }
                sum = {sum.r + c.r, sum.g + c.g, sum.b + c.b};
                ++covered;
            }
            if (covered == 0) {
                continue;
            }
            const auto byte = [](double v) { return static_cast<std::uint32_t>(std::clamp(v + 0.5, 0.0, 255.0)); };
            pixels[static_cast<std::size_t>(row) * static_cast<std::size_t>(width) + static_cast<std::size_t>(column)] =
                byte(255.0 * covered / (kFine * kFine)) << 24 | byte(sum.r / covered) << 16 | byte(sum.g / covered) << 8 | byte(sum.b / covered);
        }
    }
    return pixels;
}

}  // namespace opentony::runtime::pointer_arrow
