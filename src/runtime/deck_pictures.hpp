// The decks of the other games on THPS2's board (plans PSXAssets.md A3): a deck named by game and file ("thps3:s2dbi01a"), the 8-bit BMPs' reading and writing, and
// the board-in-play picture made of them. Header only: the launcher lists and shows the decks (core/deck_library.cpp), the game serves the chosen one in place of the
// stand-in's (hooks/kits/standalone_deck.cpp).
//
// A deck has two pictures: the shop's art (64x256, "s2d....bmp"; THPS1's "b1....bmp") and the board in play (32x64 with the trucks painted on, "s2g....bmp": the
// same name with 'g' for the third letter), the same painting upside down. THPS2, THPS3 and THPS4 have both. THPS1's
// is made at import of its Dreamcast disc's 64x256 one ("g1....bmp"); its nine Activision decks have none on the disc, so theirs is made of the art and the stand-in deck's trucks.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace opentony::runtime::decks {

constexpr int kThps1 = 1, kThps2 = 2, kThps3 = 3, kThps4 = 4;

struct Ref {
    int game = 0;        // 0: none
    std::string file;    // the art's name without ".bmp", lower case
    explicit operator bool() const { return game != 0; }
    bool operator==(const Ref&) const = default;
};

// "thps3:s2dbi01a"; anything else is no ref
[[nodiscard]] inline Ref parse(std::string_view text) {
    if (text.size() != 14 || text.substr(0, 4) != "thps" || text[5] != ':' || text[4] < '1' || text[4] > '4') {
        return {};
    }
    const std::string_view file = text.substr(6);
    if (!std::all_of(file.begin(), file.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; })) {
        return {};
    }
    return {text[4] - '0', std::string(file)};
}
[[nodiscard]] inline std::string format(const Ref& ref) { return ref ? "thps" + std::to_string(ref.game) + ":" + ref.file : std::string(); }
// The board in play's file of an art file ("" for a name that is no deck's); it may not be there (THPS1's b1acti*)
[[nodiscard]] inline std::string board_file(const Ref& ref) {
    if (ref.game == kThps1) {
        return ref.file.size() == 8 && ref.file.compare(0, 2, "b1") == 0 ? "g1" + ref.file.substr(2) + ".bmp" : std::string();
    }
    return ref.file.size() != 8 || ref.file.compare(0, 3, "s2d") != 0 ? std::string() : "s2g" + ref.file.substr(3) + ".bmp";
}

// A picture, top row first, 0xRRGGBB
struct Picture {
    int width = 0, height = 0;
    std::vector<std::uint32_t> pixels;
    [[nodiscard]] std::uint32_t at(int x, int y) const { return pixels[static_cast<std::size_t>(y * width + x)]; }
    std::uint32_t& at(int x, int y) { return pixels[static_cast<std::size_t>(y * width + x)]; }
};

// An uncompressed 8-bit BMP (the game's, and the PSX discs': a palette of up to 256, pixels from the header's offset)
[[nodiscard]] inline bool decode(const std::vector<std::uint8_t>& b, Picture& out) {
    const auto u32 = [&](std::size_t at) {
        return static_cast<std::uint32_t>(b[at] | b[at + 1] << 8 | b[at + 2] << 16) | static_cast<std::uint32_t>(b[at + 3]) << 24;
    };
    if (b.size() < 54 || b[0] != 'B' || b[1] != 'M' || u32(14) < 40 || b[28] != 8 || u32(30) != 0) {
        return false;
    }
    const std::size_t offset = u32(10), palette = 14 + u32(14);
    const auto width = static_cast<std::int32_t>(u32(18)), tall = static_cast<std::int32_t>(u32(22));
    const int height = std::abs(tall);
    if (width <= 0 || width > 1024 || height <= 0 || height > 1024 || offset < palette || offset > b.size()) {
        return false;
    }
    const std::size_t stride = (static_cast<std::size_t>(width) + 3) & ~std::size_t{3};
    if (b.size() - offset < stride * static_cast<std::size_t>(height)) {
        return false;
    }
    const std::size_t colours = std::min<std::size_t>((offset - palette) / 4, 256);
    out = {width, height, std::vector<std::uint32_t>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height))};
    for (int y = 0; y < height; ++y) {
        const std::size_t row = offset + stride * static_cast<std::size_t>(tall > 0 ? height - 1 - y : y);
        for (int x = 0; x < width; ++x) {
            const std::size_t index = b[row + static_cast<std::size_t>(x)];
            if (index < colours) {
                const std::size_t c = palette + index * 4;
                out.at(x, y) = static_cast<std::uint32_t>(b[c] | b[c + 1] << 8 | b[c + 2] << 16);
            }
        }
    }
    return true;
}

// The picture as the game's own board files are: 8 bits, 256 palette entries at 54, pixels at 1078, bottom row first. More than 256 colours are cut to 256 by
// dropping low bits until they fit
[[nodiscard]] inline std::vector<std::uint8_t> encode(const Picture& picture) {
    std::vector<std::uint32_t> palette, mapped(picture.pixels.size());
    std::vector<std::uint8_t> indices(picture.pixels.size());
    for (int drop = 0; drop < 8; ++drop) {
        const std::uint32_t mask = (0xffu << drop & 0xffu) * 0x010101u;
        palette.clear();
        for (std::size_t k = 0; k < picture.pixels.size(); ++k) {
            mapped[k] = picture.pixels[k] & mask;
        }
        palette = mapped;
        std::sort(palette.begin(), palette.end());
        palette.erase(std::unique(palette.begin(), palette.end()), palette.end());
        if (palette.size() <= 256) {
            break;
        }
    }
    for (std::size_t k = 0; k < mapped.size(); ++k) {
        indices[k] = static_cast<std::uint8_t>(std::lower_bound(palette.begin(), palette.end(), mapped[k]) - palette.begin());
    }
    const std::size_t stride = (static_cast<std::size_t>(picture.width) + 3) & ~std::size_t{3};
    std::vector<std::uint8_t> b(1078 + stride * static_cast<std::size_t>(picture.height) + 2, 0);
    const auto put = [&](std::size_t at, std::uint32_t v) {
        for (int k = 0; k < 4; ++k) {
            b[at + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(v >> (8 * k));
        }
    };
    b[0] = 'B';
    b[1] = 'M';
    put(2, static_cast<std::uint32_t>(b.size()));
    put(10, 1078);
    put(14, 40);
    put(18, static_cast<std::uint32_t>(picture.width));
    put(22, static_cast<std::uint32_t>(picture.height));
    b[26] = 1;
    b[28] = 8;
    for (std::size_t k = 0; k < palette.size(); ++k) {
        put(54 + k * 4, palette[k]);
    }
    for (int y = 0; y < picture.height; ++y) {
        std::copy_n(indices.begin() + y * picture.width, picture.width, b.begin() + static_cast<std::ptrdiff_t>(1078 + stride * static_cast<std::size_t>(picture.height - 1 - y)));
    }
    return b;
}

// The board in play of a deck with none of its own: the art upside down at half the width and a quarter the height, its margin (what the corner's colour reaches)
// in the stand-in's margin colour, and the stand-in's two trucks over it (the same painting on every THPS2 board). `stand_in` is a 32x64 board
[[nodiscard]] inline bool board_from_art(const Picture& art, const Picture& stand_in, Picture& out) {
    if (art.width != 64 || art.height != 256 || stand_in.width != 32 || stand_in.height != 64) {
        return false;
    }
    std::vector<std::uint8_t> margin(art.pixels.size(), 0);
    std::vector<int> stack = {0, 63, 64 * 255, 64 * 256 - 1};
    const std::uint32_t corner = art.at(0, 0);
    while (!stack.empty()) {
        const int k = stack.back();
        stack.pop_back();
        if (margin[static_cast<std::size_t>(k)] != 0 || art.pixels[static_cast<std::size_t>(k)] != corner) {
            continue;
        }
        margin[static_cast<std::size_t>(k)] = 1;
        const int x = k % 64, y = k / 64;
        if (x > 0) stack.push_back(k - 1);
        if (x < 63) stack.push_back(k + 1);
        if (y > 0) stack.push_back(k - 64);
        if (y < 255) stack.push_back(k + 64);
    }
    out = {32, 64, std::vector<std::uint32_t>(32 * 64)};
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 32; ++x) {
            std::uint32_t sum[3] = {0, 0, 0}, n = 0;
            for (int dy = 0; dy < 4; ++dy) {
                for (int dx = 0; dx < 2; ++dx) {
                    const std::size_t k = static_cast<std::size_t>((255 - y * 4 - dy) * 64 + 63 - x * 2 - dx);
                    if (margin[k] == 0) {
                        for (int c = 0; c < 3; ++c) {
                            sum[c] += art.pixels[k] >> (8 * c) & 0xff;
                        }
                        ++n;
                    }
                }
            }
            const bool truck = x >= 11 && x <= 21 && ((y >= 6 && y <= 15) || (y >= 47 && y <= 57));
            out.at(x, y) = truck || n < 4 ? stand_in.at(x, y) : sum[0] / n | (sum[1] / n) << 8 | (sum[2] / n) << 16;
        }
    }
    return true;
}

}  // namespace opentony::runtime::decks
