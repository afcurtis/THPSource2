// The extended park editor's steps back and its change of size, on bytes alone (park_history.hpp)
#include "host_options.hpp"
#include "park_history.hpp"

#include <cstdio>
#include <string>

using namespace opentony::runtime;
using namespace opentony::runtime::park_history;

namespace {
int g_failures = 0;
void expect(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what.c_str());
        ++g_failures;
    }
}

State empty_park(std::uint32_t version, std::uint32_t w, std::uint32_t d) {
    State s;
    s.version = version;
    s.width = w;
    s.depth = d;
    const auto layout = park_extended::cell_layout();
    s.cells.assign(static_cast<std::size_t>(w) * d * layout.stride, 0);
    for (std::size_t c = 0; c < static_cast<std::size_t>(w) * d; ++c) {
        std::fill_n(s.cells.begin() + static_cast<std::ptrdiff_t>(c * layout.stride), 2 * layout.layers, std::uint8_t{0xff});
        s.cells[c * layout.stride + layout.used] = 1;
    }
    s.items.assign(park_extended::kItemBytes * park_extended::item_records(), 0);
    for (std::size_t i = 0; i < park_extended::item_records(); ++i) {
        s.items[i * park_extended::kItemBytes + 0xc] = 0x80;
    }
    return s;
}
std::uint8_t& used(State& s, std::uint32_t x, std::uint32_t z) {
    const auto layout = park_extended::cell_layout();
    return s.cells[static_cast<std::size_t>(z * s.width + x) * layout.stride + layout.used];
}
void put(State& s, std::vector<Box>& boxes, const Box& b, std::uint8_t piece, std::uint8_t turned, bool solid) {
    const auto layout = park_extended::cell_layout();
    const std::size_t at = static_cast<std::size_t>(b.z * static_cast<std::int32_t>(s.width) + b.x) * layout.stride;
    s.cells[at + 2 * static_cast<std::size_t>(b.layer)] = piece;
    s.cells[at + 2 * static_cast<std::size_t>(b.layer) + 1] = 0;
    s.cells[at + layout.turns + static_cast<std::size_t>(b.layer)] = turned;
    for (std::int32_t z = b.z; solid && z < b.z + b.depth; ++z) {
        for (std::int32_t x = b.x; x < b.x + b.width; ++x) {
            used(s, static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(z)) = static_cast<std::uint8_t>(b.layer + 2);
        }
    }
    boxes.push_back(b);
}
void gap(State& s, std::size_t i, std::array<std::uint8_t, 12> ends) {
    std::copy(ends.begin(), ends.end(), s.items.begin() + static_cast<std::ptrdiff_t>(i * park_extended::kItemBytes));
    s.items[i * park_extended::kItemBytes + 0xc] = 1;
}
const std::uint8_t* item(const State& s, std::size_t i) { return &s.items[i * park_extended::kItemBytes]; }

void steps() {
    History h;
    const auto step = [](Kind kind, std::uint32_t x, std::size_t bytes) {
        Step s;
        s.kind = kind;
        s.x = x;
        if (kind != Kind::kTurn) {
            s.before.emplace();
            s.before->cells.resize(bytes);
        }
        return s;
    };
    h.push(step(Kind::kPark, 1, 10));
    h.push(step(Kind::kTurn, 2, 0));
    h.push(step(Kind::kTurn, 3, 0));
    expect(h.size() == 2 && h.pop()->x == 2 && h.pop()->x == 1 && !h.pop(), "turns in a row are one step");
    for (std::uint32_t i = 0; i < 150; ++i) {
        h.push(step(Kind::kPark, i, 100));
    }
    expect(h.size() == History::kMost && h.pop()->x == 149, "the most steps");
    h.clear();
    for (std::uint32_t i = 0; i < 150; ++i) {
        h.push(step(Kind::kPark, i, 100 * 100 * 0x20 + 32 * 0x2c));
    }
    expect(h.size() >= 20 && h.size() < 110 && h.pop()->x == 149, "at least 20 of the largest park's steps: " + std::to_string(h.size()));
}

void differences() {
    State a = empty_park(0, 16, 16);
    State b = a;
    std::vector<Box> boxes;
    put(b, boxes, {3, 4, 0, 1, 1}, 7, 0, true);
    put(b, boxes, {3, 4, 1, 1, 1}, 8, 2, false);
    Difference d = difference(a, b);
    expect(d.go.empty() && d.come.size() == 2 && d.come[0].layer == 0 && d.come[1].piece == 8 && d.come[1].turn == 2 && d.come[1].x == 3 && d.come[1].z == 4, "what comes, ground first");
    d = difference(b, a);
    expect(d.come.empty() && d.go.size() == 2 && d.go[0].layer == 1, "what goes, top first");
    State c = b;
    c.cells[(4 * 16 + 3) * park_extended::cell_layout().stride + park_extended::cell_layout().turns + 1] = 3;
    d = difference(b, c);
    expect(d.go.size() == 1 && d.come.size() == 1 && d.come[0].turn == 3, "a turned piece goes and comes");
}

void sizes() {
    State s = empty_park(2, 30, 30);
    std::vector<Box> boxes;
    put(s, boxes, {10, 12, 0, 2, 2}, 5, 1, true);        // stays in 16 x 16: cells 7 to 22
    put(s, boxes, {10, 12, 1, 1, 1}, 6, 0, false);
    put(s, boxes, {22, 9, 0, 2, 1}, 5, 0, true);         // half over the edge
    put(s, boxes, {22, 9, 1, 1, 1}, 6, 0, false);        // on its inner half
    put(s, boxes, {2, 2, 0, 1, 1}, 9, 3, false);         // outside
    gap(s, 0, {10, 10, 1, 0, 12, 12, 0, 2, 3, 3, 3, 3});
    s.items[4 + 1] = 12;
    gap(s, 1, {10, 22, 1, 1, 12, 9, 0, 0, 0, 0, 0, 0});
    const Resized small = resized(s, boxes, 0, 16, 16);
    expect(small.dx == -7 && small.dz == -7 && small.pieces_cut == 3 && small.gaps_cut == 1, "cut: " + std::to_string(small.pieces_cut) + " pieces, " + std::to_string(small.gaps_cut) + " gaps");
    State park = small.park;
    expect(park.width == 16 && park.version == 0 && ref(park, 5 * 16 + 3, 0) == 5 && turn(park, 5 * 16 + 3, 0) == 1 && ref(park, 5 * 16 + 3, 1) == 6 && used(park, 4, 6) == 2, "what stays, moved");
    expect(ref(park, 2 * 16 + 15, 0) == 0xffff && ref(park, 2 * 16 + 15, 1) == 0xffff && used(park, 15, 2) == 1, "the half piece and what stood on it are gone");
    expect(item(park, 0)[0xc] == 1 && item(park, 0)[0] == 3 && item(park, 0)[4] == 5 && item(park, 1)[0xc] == 0x80, "a gap moves, one without its piece is free");
    expect(item(park, 0)[8] == 3 && item(park, 0)[10] == 3, "a reach that fits stays");
    // up again: what is left is where it was, and nothing is lost
    std::vector<Box> left = {{3, 5, 0, 2, 2}, {3, 5, 1, 1, 1}};
    const Resized large = resized(park, left, 6, 100, 100);
    expect(large.pieces_cut == 0 && large.gaps_cut == 0 && large.dx == 42, "nothing cut going up");
    State up = large.park;
    expect(up.cells.size() == 100u * 100u * park_extended::cell_layout().stride && ref(up, 47 * 100 + 45, 0) == 5 && used(up, 46, 48) == 2 && used(up, 0, 0) == 1 && ref(up, 0, 9) == 0xffff, "in the middle of 100 x 100");
    const Resized back = resized(up, {{45, 47, 0, 2, 2}, {45, 47, 1, 1, 1}}, 0, 16, 16);
    expect(back.park.cells == park.cells && back.park.items == park.items, "up and down gives the same park");
    // a pool keeps to even cells, and the park goes to the side that keeps it whole
    State pool = empty_park(2, 30, 30);
    std::vector<Box> one;
    put(pool, one, {16, 6, 0, 8, 8, true}, 5, 0, false);
    const Resized even = resized(pool, one, 0, 16, 16);
    expect(even.dx == -8 && even.dz == -6 && even.pieces_cut == 0, "a pool: " + std::to_string(even.dx) + ", " + std::to_string(even.dz));
    // a reach over the new edge
    State r = empty_park(2, 30, 30);
    std::vector<Box> two;
    put(r, two, {7, 7, 0, 1, 1}, 5, 0, false);
    put(r, two, {22, 22, 0, 1, 1}, 5, 0, false);
    gap(r, 31, {7, 22, 0, 0, 7, 22, 0, 0, 3, 3, 3, 3});
    const State edge = resized(r, two, 0, 16, 16).park;
    expect(item(edge, 31)[0xc] == 1 && item(edge, 31)[8] == 3 && item(edge, 31)[10] == 0 && item(edge, 31)[9] == 0 && item(edge, 31)[11] == 3, "a reach stops at the edge, the 32nd gap");
}
}  // namespace

int main() {
    host_options().park_unlimited = true;
    steps();
    differences();
    sizes();
    std::printf("park_history: %s\n", g_failures == 0 ? "ok" : "failed");
    return g_failures == 0 ? 0 : 1;
}
