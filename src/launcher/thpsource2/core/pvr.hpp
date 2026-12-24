// The Dreamcast's .PVR pictures (plans dreamcastTHPS1.md D2): "PVRT", u32 size, u8 pixel format (0 1555, 1 565, 2 4444), u8 data format, u16 width, u16 height, the texels; often a
// "GBIX" block of 16 bytes before it. Read so far: data format 9, plain rows, which the 121 boards (b_*.pvr) are. Header only; the files are untrusted.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "runtime/deck_pictures.hpp"

namespace thpsource2::pvr {

using Picture = opentony::runtime::decks::Picture;

[[nodiscard]] inline std::uint32_t colour(std::uint16_t p, int format) {   // 0xRRGGBB; the alpha of 1555 and 4444 is left out
    const auto wide = [](int v, int most) { return static_cast<std::uint32_t>((v * 255 + most / 2) / most); };
    switch (format) {
    case 0: return wide(p >> 10 & 31, 31) << 16 | wide(p >> 5 & 31, 31) << 8 | wide(p & 31, 31);
    case 1: return wide(p >> 11 & 31, 31) << 16 | wide(p >> 5 & 63, 63) << 8 | wide(p & 31, 31);
    default: return wide(p >> 8 & 15, 15) << 16 | wide(p >> 4 & 15, 15) << 8 | wide(p & 15, 15);
    }
}

[[nodiscard]] inline bool decode(const std::vector<std::uint8_t>& b, Picture& out) {
    const auto tag = [&](std::size_t at, const char* text) { return b.size() >= at + 16 && std::equal(text, text + 4, b.begin() + static_cast<std::ptrdiff_t>(at)); };
    const std::size_t at = tag(0, "GBIX") ? 16 : 0;
    if (!tag(at, "PVRT") || b[at + 8] > 2 || b[at + 9] != 9) {
        return false;
    }
    const int width = b[at + 12] | b[at + 13] << 8, height = b[at + 14] | b[at + 15] << 8;
    const std::size_t texels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (width == 0 || height == 0 || width > 1024 || height > 1024 || (b.size() - at - 16) / 2 < texels) {
        return false;
    }
    out = {width, height, std::vector<std::uint32_t>(texels)};
    for (std::size_t k = 0; k < texels; ++k) {
        const std::size_t from = at + 16 + 2 * k;
        out.pixels[k] = colour(static_cast<std::uint16_t>(b[from] | b[from + 1] << 8), b[at + 8]);
    }
    return true;
}

// Each `across` x `down` texels made one, their mean
[[nodiscard]] inline Picture shrink(const Picture& from, int across, int down) {
    Picture out{from.width / across, from.height / down, {}};
    for (int y = 0; y < out.height; ++y) {
        for (int x = 0; x < out.width; ++x) {
            std::uint32_t sum[3] = {};
            for (int k = 0; k < across * down; ++k) {
                const std::uint32_t c = from.at(x * across + k % across, y * down + k / across);
                for (int part = 0; part < 3; ++part) {
                    sum[part] += c >> (8 * part) & 0xff;
                }
            }
            const auto n = static_cast<std::uint32_t>(across * down);
            out.pixels.push_back((sum[0] + n / 2) / n | (sum[1] + n / 2) / n << 8 | (sum[2] + n / 2) / n << 16);
        }
    }
    return out;
}

// At most `most` colours: the colours are cut in two at the middle of the widest channel, the widest box first, and each box becomes its mean
inline void reduce_colours(Picture& picture, std::size_t most = 256) {
    struct Box {
        std::size_t from, to;
        int part = 0, width = 0;
    };
    std::vector<std::uint32_t> order(picture.pixels.size());   // places in the picture
    for (std::size_t k = 0; k < order.size(); ++k) {
        order[k] = static_cast<std::uint32_t>(k);
    }
    const auto value = [&](std::uint32_t place, int part) { return static_cast<int>(picture.pixels[place] >> (8 * part) & 0xff); };
    const auto measure = [&](Box& box) {
        box.width = 0;
        for (int part = 0; part < 3; ++part) {
            int low = 255, high = 0;
            for (std::size_t k = box.from; k < box.to; ++k) {
                low = std::min(low, value(order[k], part));
                high = std::max(high, value(order[k], part));
            }
            if (high - low > box.width) {
                box.width = high - low;
                box.part = part;
            }
        }
    };
    std::vector<Box> boxes{{0, order.size()}};
    measure(boxes[0]);
    while (boxes.size() < most) {
        const auto widest = std::max_element(boxes.begin(), boxes.end(), [](const Box& a, const Box& b) { return a.width < b.width; });
        if (widest->width == 0) {
            break;   // every colour has its own
        }
        const int part = widest->part;
        const auto first = order.begin() + static_cast<std::ptrdiff_t>(widest->from), last = order.begin() + static_cast<std::ptrdiff_t>(widest->to);
        std::stable_sort(first, last, [&](std::uint32_t a, std::uint32_t b) { return value(a, part) < value(b, part); });
        std::size_t cut = (widest->from + widest->to) / 2;   // never between two of the same value
        while (cut < widest->to && value(order[cut], part) == value(order[cut - 1], part)) {
            ++cut;
        }
        if (cut == widest->to) {
            for (cut = (widest->from + widest->to) / 2; value(order[cut], part) == value(order[cut - 1], part);) {
                --cut;
            }
        }
        Box rest{cut, widest->to};
        widest->to = cut;
        measure(*widest);
        measure(rest);
        boxes.push_back(rest);
    }
    for (const Box& box : boxes) {
        std::uint64_t sum[3] = {};
        for (std::size_t k = box.from; k < box.to; ++k) {
            for (int part = 0; part < 3; ++part) {
                sum[part] += static_cast<std::uint64_t>(value(order[k], part));
            }
        }
        const std::uint64_t n = std::max<std::uint64_t>(box.to - box.from, 1);
        const auto mean = static_cast<std::uint32_t>((sum[0] + n / 2) / n | (sum[1] + n / 2) / n << 8 | (sum[2] + n / 2) / n << 16);
        for (std::size_t k = box.from; k < box.to; ++k) {
            picture.pixels[order[k]] = mean;
        }
    }
}

// An uncompressed 24-bit BMP, bottom row first
[[nodiscard]] inline std::vector<std::uint8_t> bmp24(const Picture& picture) {
    const std::size_t stride = (static_cast<std::size_t>(picture.width) * 3 + 3) & ~std::size_t{3};
    std::vector<std::uint8_t> b(54 + stride * static_cast<std::size_t>(picture.height), 0);
    const auto put = [&](std::size_t at, std::size_t v) {
        for (std::size_t k = 0; k < 4; ++k) {
            b[at + k] = static_cast<std::uint8_t>(v >> (8 * k));
        }
    };
    b[0] = 'B';
    b[1] = 'M';
    put(2, b.size());
    put(10, 54);
    put(14, 40);
    put(18, static_cast<std::size_t>(picture.width));
    put(22, static_cast<std::size_t>(picture.height));
    b[26] = 1;
    b[28] = 24;
    for (int y = 0; y < picture.height; ++y) {
        std::size_t at = 54 + stride * static_cast<std::size_t>(picture.height - 1 - y);
        for (int x = 0; x < picture.width; ++x) {
            for (int part = 0; part < 3; ++part) {
                b[at++] = static_cast<std::uint8_t>(picture.at(x, y) >> (8 * part));
            }
        }
    }
    return b;
}

}  // namespace thpsource2::pvr
