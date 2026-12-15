// park_format.hpp: a park survives encode and decode; damaged files are refused; the capacity holds the largest park.
#include "park_format.hpp"

#include <algorithm>
#include <array>
#include <cstdio>

using namespace opentony::runtime::park_format;

namespace {

int g_failures = 0;
void expect(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++g_failures;
    }
}

Park sample(std::uint16_t width, std::uint16_t depth, std::size_t layers) {
    Park park;
    park.size_index = 2;
    park.theme = 3;
    park.width = width;
    park.depth = depth;
    park.cells.resize(static_cast<std::size_t>(width) * depth);
    for (std::size_t i = 0; i < park.cells.size(); ++i) {
        Cell& cell = park.cells[i];
        cell.layers.resize(layers);
        cell.used = static_cast<std::uint8_t>(1 + i % layers);
        for (std::size_t k = 0; k < cell.used; ++k) {
            cell.layers[k].piece = static_cast<std::uint16_t>((i * 7 + k) % 300);
            cell.layers[k].turn = static_cast<std::uint8_t>((i + k) & 3);
        }
    }
    park.gaps.resize(10);
    for (std::size_t g = 0; g < park.gaps.size(); ++g) {
        for (std::size_t b = 0; b < kGapBytes; ++b) {
            park.gaps[g][b] = static_cast<std::uint8_t>(g * 31 + b);
        }
    }
    for (std::size_t b = 0; b < kScoreBytes; ++b) {
        park.scores[b] = static_cast<std::uint8_t>(b ^ 0x5a);
    }
    return park;
}

bool same(const Park& a, const Park& b, std::size_t layers) {
    if (a.size_index != b.size_index || a.theme != b.theme || a.width != b.width || a.depth != b.depth || a.cells.size() != b.cells.size() || a.gaps != b.gaps ||
        a.scores != b.scores) {
        return false;
    }
    for (std::size_t i = 0; i < a.cells.size(); ++i) {
        if (a.cells[i].used != b.cells[i].used) {
            return false;
        }
        for (std::size_t k = 0; k < layers; ++k) {
            const Layer none{};
            const Layer& x = k < a.cells[i].layers.size() ? a.cells[i].layers[k] : none;
            const Layer& y = k < b.cells[i].layers.size() ? b.cells[i].layers[k] : none;
            if (x.piece != y.piece || x.turn != y.turn) {
                return false;
            }
        }
    }
    return true;
}

}  // namespace

int main() {
    {
        const std::uint8_t text[] = "123456789";
        expect(crc32(text, 9) == 0xcbf43926u, "crc32 check value");
    }
    for (const auto& [w, d, layers] : {std::array<std::size_t, 3>{30, 30, 5}, {60, 6, 5}, {60, 60, 10}, {100, 100, 10}}) {
        const Park park = sample(static_cast<std::uint16_t>(w), static_cast<std::uint16_t>(d), layers);
        const std::vector<std::uint8_t> bytes = encode(park);
        std::string error;
        const auto back = decode(bytes.data(), bytes.size(), &error);
        expect(back.has_value(), "decode of an encoded park");
        expect(back && same(park, *back, layers), "park round trip");
        const auto length = file_length([&](std::size_t at, std::uint8_t* out, std::size_t n) { std::copy_n(bytes.begin() + static_cast<std::ptrdiff_t>(at), n, out); },
                                        bytes.size());
        expect(length == bytes.size(), "file_length finds the END chunk");
        // a buffer padded past the file (the game rounds to 128 bytes) still decodes
        std::vector<std::uint8_t> padded = bytes;
        padded.resize(bytes.size() + 100, 0);
        expect(decode(padded.data(), padded.size()).has_value(), "decode with padding after END");
    }
    // the capacity holds the largest park the editor makes with every layer stored, the most gaps
    expect(image_bytes(100, 100, 10, 32) <= kImageCapacity, "capacity holds 100x100, 10 layers, 32 gaps");
    {
        Park full = sample(100, 100, 10);
        for (Cell& cell : full.cells) {
            cell.used = 10;
            for (Layer& layer : cell.layers) {
                layer.piece = 1;
            }
        }
        full.gaps.resize(32);
        expect(encode(full).size() == image_bytes(100, 100, 10, 32), "image_bytes is the full park's size");
    }
    // damage
    {
        const std::vector<std::uint8_t> bytes = encode(sample(16, 16, 5));
        std::vector<std::uint8_t> bad = bytes;
        bad[40] ^= 1;
        std::string error;
        expect(!decode(bad.data(), bad.size(), &error).has_value() && error == "chunk CRC does not match", "a flipped byte is refused");
        bad = bytes;
        bad.resize(bytes.size() - 5);
        expect(!decode(bad.data(), bad.size()).has_value(), "a cut file is refused");
        bad = bytes;
        bad[0] = 'X';
        expect(!decode(bad.data(), bad.size()).has_value() && !is_park(bad.data(), bad.size()), "another magic is not a park");
        const std::uint8_t retail[] = {0x25, 0x4e, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        expect(!is_park(retail, sizeof retail), "a retail .prk is not this format");
    }
    if (g_failures == 0) {
        std::printf("park_format: all passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
