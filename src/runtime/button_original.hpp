// The PlayStation games' own button pictures (Button icons "Original PSX", Set::kOriginalPsx; plans LaunchFixes.md M4c2), out of the player's game files: THPS2's PC data
// still has the PlayStation version's prompt pictures (data\S2PRMPT*.BMP and its like in ALL.PKR, nothing shows them; THPS3's and THPS4's discs have the same bytes),
// so no disc is needed. Nothing of them is in this repository. What the games never drew (the sticks and their clicks), and any file that is not there, is drawn by
// button_art.hpp in texels as coarse.
//
// The pictures were made for 512 x 240 on a 4:3 screen: a texel is 0.625 times as wide as high. They are drawn as the 2D layer draws its art (OT_HUD_FILTER=sharp): whole
// texels, only the last pixel at a texel's edge blended.
#pragma once

#include "button_art.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace opentony::runtime::prompts::original {

constexpr float kTexelWidth = 0.625f;

struct Box {
    int x, y, width, height;   // of a file 32 wide (kPairWidth); a width of 0: the whole picture
};
constexpr int kPairWidth = 32;
struct Source {
    const char* file;          // nullptr: the games have no picture of it
    Box box;
    int glyph = 0;             // of a .fnt
};
// By button (enum Button), then the d-pad and sticks (enum Shared)
constexpr std::array<Source, kButtons + kSharedCount> kSources = {{
    {"s2prmpt3.bmp", {}}, {"s2prmpt1.bmp", {}}, {"s2prmpt0.bmp", {}},                                  // square, cross, circle
    {"s2l1l2.bmp", {0, 6, 32, 9}},                                                                     // L1's plate, the arrows over and under the pair left out
    {"s2prmpt2.bmp", {}},                                                                              // triangle
    {"s2r1r2.bmp", {0, 6, 32, 9}}, {"s2l1l2.bmp", {0, 15, 32, 9}}, {"s2r1r2.bmp", {0, 15, 32, 9}},     // R1, L2, R2
    {"s2edsele.bmp", {}}, {"s2edstar.bmp", {}},
    {nullptr, {}}, {nullptr, {}},                                                                      // L3, R3
    {"s2prmpt6.bmp", {}}, {"s2prmpt5.bmp", {}}, {"s2prmpt4.bmp", {}},                                  // the d-pad whole, up and down, left and right
// one way alone: the arrows THPS4 has in its texts, as the d-pad's own keys point inwards
    {"s2symbol.fnt", {}, 6}, {"s2symbol.fnt", {}, 7}, {"s2symbol.fnt", {}, 4}, {"s2symbol.fnt", {}, 5},   // up, down, left, right
    {nullptr, {}}, {nullptr, {}},
}};
// The entry of a picture of this set; -1 for another set's
constexpr int source_of(int picture) {
    if (picture >= kPsxShared && picture < kPictureCount) {
        return kButtons + picture - kPsxShared;
    }
    const int first = static_cast<int>(Set::kOriginalPsx) * kButtons;
    return picture >= first && picture < first + kButtons ? picture - first : -1;
}

using art::Picture;

// An uncompressed 4-, 8- or 24-bit BMP, magenta clear; an empty picture for anything else
inline Picture read_bmp(const std::vector<std::uint8_t>& bytes) {
    const auto word = [&](std::size_t at) {
        return static_cast<std::uint32_t>(bytes[at]) | static_cast<std::uint32_t>(bytes[at + 1]) << 8 | static_cast<std::uint32_t>(bytes[at + 2]) << 16 | static_cast<std::uint32_t>(bytes[at + 3]) << 24;
    };
    if (bytes.size() < 54 || bytes[0] != 'B' || bytes[1] != 'M' || word(30) != 0) {
        return {};
    }
    const std::size_t pixels = word(10), palette = 14 + static_cast<std::size_t>(word(14));
    const auto width = static_cast<std::int32_t>(word(18)), signed_height = static_cast<std::int32_t>(word(22));
    const std::size_t bits = bytes[28];
    if (width < 1 || width > 1024 || signed_height < -1024 || signed_height > 1024 || signed_height == 0 || (bits != 4 && bits != 8 && bits != 24)) {
        return {};
    }
    const int height = std::abs(signed_height);
    const std::size_t stride = (static_cast<std::size_t>(width) * bits + 31) / 32 * 4;
    if (pixels > bytes.size() || bytes.size() - pixels < stride * static_cast<std::size_t>(height)) {
        return {};
    }
    Picture out{width, height, {}};
    out.argb.reserve(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    for (int y = 0; y < height; ++y) {
        const std::size_t row = pixels + stride * static_cast<std::size_t>(signed_height > 0 ? height - 1 - y : y);
        for (std::size_t x = 0; x < static_cast<std::size_t>(width); ++x) {
            std::size_t at = row + 3 * x;
            if (bits != 24) {
                const std::size_t index = bits == 8 ? bytes[row + x] : bytes[row + x / 2] >> (x % 2 == 0 ? 4 : 0) & 15;
                at = palette + 4 * index;
                if (at + 4 > pixels) {
                    return {};
                }
            }
            const std::uint32_t blue = bytes[at], green = bytes[at + 1], red = bytes[at + 2];
            const bool clear = red > 0xf0 && green < 0x10 && blue > 0xf0;
            out.argb.push_back(clear ? 0 : 0xff000000u | red << 16 | green << 8 | blue);
        }
    }
    return out;
}

// A glyph of a .fnt (assets/fnt_asset.hpp): a count, 16 bytes a glyph (words across, rows, base, width), 16 colours of 5 bits (red lowest, 0 clear), 4-bit texels
inline Picture read_glyph(const std::vector<std::uint8_t>& bytes, int wanted) {
    const auto half = [&](std::size_t at) { return static_cast<std::uint32_t>(bytes[at]) | static_cast<std::uint32_t>(bytes[at + 1]) << 8; };
    if (bytes.size() < 4 || half(2) != 0 || static_cast<std::uint32_t>(wanted) >= half(0) || bytes.size() < 4 + 16 * static_cast<std::size_t>(half(0)) + 32) {
        return {};
    }
    const std::size_t palette = 4 + 16 * static_cast<std::size_t>(half(0));
    std::size_t at = palette + 32;
    for (int k = 0;; ++k) {
        const std::size_t record = 4 + 16 * static_cast<std::size_t>(k), across = half(record), rows = bytes[record + 4], size = across * rows * 2;
        if (across == 0 || across > 256 || rows == 0 || size > bytes.size() - at) {
            return {};
        }
        if (k < wanted) {
            at = std::min(bytes.size(), at + size + (across * rows % 2 != 0 ? 2 : 0));
            continue;
        }
        Picture out{static_cast<int>(across * 4), static_cast<int>(rows), {}};
        for (std::size_t texel = 0; texel < size * 2; ++texel) {
            const std::uint32_t colour = half(palette + 2 * static_cast<std::size_t>(bytes[at + texel / 2] >> (4 * (texel % 2)) & 15));
            const auto light = [&](int shift) { return (colour >> shift & 31u) * 255u / 31u; };
            out.argb.push_back(colour == 0 ? 0 : 0xff000000u | light(0) << 16 | light(5) << 8 | light(10));
        }
        return out;
    }
}

// The part of `from` in `box` (all of it when it is not inside), without the clear rows and columns round it
inline Picture cut(const Picture& from, Box box) {
    const int finer = std::max(1, from.width / kPairWidth);   // (a mod's file, drawn finer)
    box = {box.x * finer, box.y * finer, box.width * finer, box.height * finer};
    if (box.width == 0 || box.x + box.width > from.width || box.y + box.height > from.height) {
        box = {0, 0, from.width, from.height};
    }
    int left = box.x + box.width, right = -1, top = box.y + box.height, bottom = -1;
    const auto texel = [&](int x, int y) { return from.argb[static_cast<std::size_t>(y) * static_cast<std::size_t>(from.width) + static_cast<std::size_t>(x)]; };
    for (int y = box.y; y < box.y + box.height; ++y) {
        for (int x = box.x; x < box.x + box.width; ++x) {
            if (texel(x, y) != 0) {
                left = std::min(left, x), right = std::max(right, x), top = std::min(top, y), bottom = std::max(bottom, y);
            }
        }
    }
    if (right < 0) {
        return {};
    }
    Picture out{right - left + 1, bottom - top + 1, {}};
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            out.argb.push_back(texel(x, y));
        }
    }
    return out;
}

// The part of `from` that each pixel of a width x height picture covers, averaged; the texels fill the picture's middle in their own shape. `pixel`: how many of the
// target's pixels across are as long as one down (1 but for the PlayStation's own 512 x 240, 1.6)
inline Picture place(const Picture& from, int width, int height, float pixel) {
    Picture out{width, height, std::vector<std::uint32_t>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0)};
    const float down = std::min(static_cast<float>(height) / static_cast<float>(from.height), static_cast<float>(width) / (static_cast<float>(from.width) * kTexelWidth * pixel));
    const float across = down * kTexelWidth * pixel;
    const float left = (static_cast<float>(width) - across * static_cast<float>(from.width)) * 0.5f, top = (static_cast<float>(height) - down * static_cast<float>(from.height)) * 0.5f;
    for (int y = 0; y < height; ++y) {
        const float y0 = (static_cast<float>(y) - top) / down, y1 = (static_cast<float>(y + 1) - top) / down;
        for (int x = 0; x < width; ++x) {
            const float x0 = (static_cast<float>(x) - left) / across, x1 = (static_cast<float>(x + 1) - left) / across;
            float sum[4] = {};
            for (int v = std::max(0, static_cast<int>(std::floor(y0))); v < from.height && static_cast<float>(v) < y1; ++v) {
                for (int u = std::max(0, static_cast<int>(std::floor(x0))); u < from.width && static_cast<float>(u) < x1; ++u) {
                    const std::uint32_t texel = from.argb[static_cast<std::size_t>(v) * static_cast<std::size_t>(from.width) + static_cast<std::size_t>(u)];
                    const float part = std::max(0.0f, std::min(y1, static_cast<float>(v + 1)) - std::max(y0, static_cast<float>(v))) *
                                       std::max(0.0f, std::min(x1, static_cast<float>(u + 1)) - std::max(x0, static_cast<float>(u))) * static_cast<float>(texel >> 24) / 255.0f;
                    sum[3] += part;
                    for (int c = 0; c < 3; ++c) {
                        sum[c] += part * static_cast<float>(texel >> (8 * c) & 0xffu);
                    }
                }
            }
            const float whole = (x1 - x0) * (y1 - y0);
            std::uint32_t& texel = out.argb[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
            if (sum[3] > 0.0f) {
                texel = static_cast<std::uint32_t>(std::min(1.0f, sum[3] / whole) * 255.0f + 0.5f) << 24;
                for (int c = 0; c < 3; ++c) {
                    texel |= static_cast<std::uint32_t>(std::min(255.0f, sum[c] / sum[3] + 0.5f)) << (8 * c);
                }
            }
        }
    }
    return out;
}

// Our own drawing in the games' texels and their 15-bit colours: for what they have no picture of
inline Picture stand_in(int picture) {
    constexpr int kRows = 14, kFine = 8;
    const Picture fine = art::picture(picture, kRows * kFine);
    const int columns = std::max(1, static_cast<int>(std::lround(static_cast<float>(fine.width) / static_cast<float>(kFine) / kTexelWidth)));
    Picture out{columns, kRows, {}};
    for (int y = 0; y < kRows; ++y) {
        for (int x = 0; x < columns; ++x) {
            std::uint32_t sum[4] = {};
            std::uint32_t count = 0;
            const int from = x * fine.width / columns, to = std::max(from + 1, (x + 1) * fine.width / columns);
            for (int v = y * kFine; v < (y + 1) * kFine; ++v) {
                for (int u = from; u < to; ++u, ++count) {
                    const std::uint32_t texel = fine.argb[static_cast<std::size_t>(v) * static_cast<std::size_t>(fine.width) + static_cast<std::size_t>(u)], alpha = texel >> 24;
                    sum[3] += alpha;
                    for (int c = 0; c < 3; ++c) {
                        sum[c] += (texel >> (8 * c) & 0xffu) * alpha;
                    }
                }
            }
            std::uint32_t texel = 0;
            if (sum[3] >= count * 128u) {
                texel = 0xff000000u;
                for (int c = 0; c < 3; ++c) {
                    texel |= (sum[c] / sum[3] >> 3) * 255u / 31u << (8 * c);
                }
            }
            out.argb.push_back(texel);
        }
    }
    return out;
}

// A picture of the Original PSX set, `height` pixels tall and `width` wide (0: as wide as it is on square pixels); on the
// PlayStation's own resolution its own size, whatever is asked. `read` answers a game file's bytes (empty: not there)
template <typename Read>
Picture picture(int number, int width, int height, const Read& read, bool* own = nullptr) {
    height = std::max(height, 4);
    const float square = static_cast<float>(height) * aspect(number);
    width = std::max(4, width != 0 ? width : static_cast<int>(std::lround(square)));
    const Source& source = kSources[static_cast<std::size_t>(source_of(number))];
    Picture texels;
    if (source.file != nullptr) {
        const std::vector<std::uint8_t> bytes = read(source.file);
        texels = bytes.size() > 2 && bytes[0] == 'B' && bytes[1] == 'M' ? read_bmp(bytes) : read_glyph(bytes, source.glyph);
    }
    if (texels.width != 0) {
        texels = cut(texels, source.box);
    }
    if (own != nullptr) {
        *own = texels.width == 0;
    }
    if (texels.width == 0) {
        texels = stand_in(number);
    }
    const float pixel = static_cast<float>(width) / square;
    if (pixel > 1.3f && pixel < 2.0f && height >= 7 && height <= 18) {   // the PlayStation's own 512 x 240: texel for pixel, as its games drew them, a little taller than asked
        return texels;
    }
    return place(texels, width, height, std::fabs(pixel - 1.0f) < 0.08f ? 1.0f : pixel);
}

}  // namespace opentony::runtime::prompts::original
