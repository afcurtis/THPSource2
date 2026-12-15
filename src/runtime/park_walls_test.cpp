// park_walls.hpp: the 30x30 surroundings laid out for a bigger park: edge pieces along the edges, corner pieces once, middle pieces tiled, a model per object.
#include "park_walls.hpp"

#include <cstdio>

using namespace opentony::runtime::park_walls;

namespace {

int g_failures = 0;
void expect(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++g_failures;
    }
}

void put32(std::vector<std::uint8_t>& d, std::uint32_t v) {
    for (int k = 0; k < 4; ++k) {
        d.push_back(static_cast<std::uint8_t>(v >> (8 * k)));
    }
}
std::uint32_t get32(const std::vector<std::uint8_t>& d, std::size_t at) {
    return d[at] | (d[at + 1] << 8) | (d[at + 2] << 16) | (static_cast<std::uint32_t>(d[at + 3]) << 24);
}

// three objects (an edge piece on +x, a corner piece, a middle piece), a model each of 8 bytes, no tags, names, two trailing words
std::vector<std::uint8_t> sample() {
    const std::int32_t positions[3][3] = {{5100, -1020, 2040}, {-5100, -1020, -5100}, {0, -5440, 0}};
    std::vector<std::uint8_t> d = {4, 0, 2, 0};
    put32(d, 0);   // tag offset, below
    put32(d, 3);
    for (std::uint32_t o = 0; o < 3; ++o) {
        put32(d, 0x2000);
        for (const std::int32_t p : positions[o]) {
            put32(d, static_cast<std::uint32_t>(p * 4096));
        }
        put32(d, 0);
        d.push_back(0);
        d.push_back(0);
        d.push_back(static_cast<std::uint8_t>(o));
        d.push_back(0);
        put32(d, 0);
        put32(d, 0);
        put32(d, 0);
    }
    put32(d, 3);
    const std::size_t offsets = d.size();
    d.resize(d.size() + 12);
    for (std::uint32_t m = 0; m < 3; ++m) {
        const std::uint32_t at = static_cast<std::uint32_t>(d.size());
        for (int k = 0; k < 4; ++k) {
            d[offsets + 4 * m + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(at >> (8 * k));
        }
        put32(d, 0xa0 + m);
        put32(d, 0xb0 + m);
    }
    const std::uint32_t tags = static_cast<std::uint32_t>(d.size());
    for (int k = 0; k < 4; ++k) {
        d[4 + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(tags >> (8 * k));
    }
    put32(d, 0xffffffffu);
    put32(d, 0x111);
    put32(d, 0x222);
    put32(d, 0x333);
    put32(d, 0);
    put32(d, 0);
    return d;
}

}  // namespace

int main() {
    const std::vector<std::uint8_t> source = sample();
    for (const auto& [half, objects] : {std::pair<std::int32_t, std::uint32_t>{5100, 3}, {10200, 2 + 1 + 4}, {17000, 4 + 1 + 16}}) {
        std::string error;
        const auto out = expand(source, 5100, half, &error);
        expect(out.has_value(), "expand");
        if (!out) {
            std::printf("  %s\n", error.c_str());
            continue;
        }
        const std::vector<std::uint8_t>& d = *out;
        const std::uint32_t count = get32(d, 8);
        expect(count == objects, "object count");
        const std::size_t table = 12 + 36 * count;
        expect(get32(d, table) == count, "a model per object");
        std::int32_t far_x = 0;
        for (std::uint32_t o = 0; o < count; ++o) {
            const std::size_t at = 12 + 36 * o;
            expect((d[at + 22] | (d[at + 23] << 8)) == static_cast<int>(o), "object o uses model o");
            const std::int32_t x = static_cast<std::int32_t>(get32(d, at + 4)) / 4096;
            far_x = x > far_x ? x : far_x;
            const std::uint32_t model = get32(d, table + 4 + 4 * o);
            expect(model + 8 <= get32(d, 4), "model before the tags");
        }
        expect(far_x >= half && far_x <= half + 8, "the +x edge piece is on the new edge");
        const std::size_t names = get32(d, 4) + 4;
        expect(get32(d, names + 4 * count) == 0 && d.size() == names + 4 * count + 8, "names, then the rest of the file");
    }
    expect(!expand({1, 2, 3}, 5100, 10200).has_value(), "a short file is refused");
    if (g_failures == 0) {
        std::printf("park_walls: all passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
