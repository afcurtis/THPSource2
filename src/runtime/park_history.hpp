// The extended park editor's undo and its change of size (docs/CUSTOM_PARKS.md, "Undo and change of size"): a park as it was, the steps back, and a park moved into another
// grid. Bytes only, no game memory: level_editor_undo.cpp takes a state from the game and puts it back, park_history_test drives this.
#pragma once

#include "park_extended.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <utility>
#include <vector>

namespace opentony::runtime::park_history {

// The rows of cells (width * depth, park_extended::cell_layout) and the item records as the game keeps them, no gap half made; piece numbers are the theme's own
struct State {
    std::uint32_t theme = 0;
    std::uint32_t version = 0;
    std::uint32_t width = 0;
    std::uint32_t depth = 0;
    std::vector<std::uint8_t> cells;
    std::vector<std::uint8_t> items;
    std::vector<std::uint8_t> scores;      // the park's eight best runs, its name and whether it is a new one: put back only where a new park took them
    std::vector<std::uint8_t> name;
    std::uint8_t is_new = 0;
    std::uint8_t name_dirty = 0;

    [[nodiscard]] bool same_park(const State& o) const {
        return theme == o.theme && version == o.version && width == o.width && depth == o.depth && cells == o.cells && items == o.items;
    }
};

enum class Kind : std::uint8_t { kPark, kNewPark, kTurn };       // cells and gaps; a new park (the name and the scores too); the piece in hand turned

struct Step {
    Kind kind = Kind::kPark;
    std::uint32_t x = 0;      // where the cursor was
    std::uint32_t z = 0;
    std::uint32_t turn = 0;   // the piece in hand's before a kTurn
    std::optional<State> before;
};

class History {
public:
    static constexpr std::size_t kMost = 100;                     // steps kept...
    static constexpr std::size_t kMostBytes = 32u << 20;          // ...and their bytes (the largest park takes 320 KB a step)

    void push(Step step) {
        if (step.kind == Kind::kTurn && !steps_.empty() && steps_.back().kind == Kind::kTurn) {
            return;   // turned on and on: one step, back to how it was first
        }
        bytes_ += size_of(step);
        steps_.push_back(std::move(step));
        while (steps_.size() > kMost || (bytes_ > kMostBytes && steps_.size() > 1)) {
            bytes_ -= size_of(steps_.front());
            steps_.pop_front();
        }
    }
    std::optional<Step> pop() {
        if (steps_.empty()) {
            return std::nullopt;
        }
        Step step = std::move(steps_.back());
        steps_.pop_back();
        bytes_ -= size_of(step);
        return step;
    }
    void clear() {
        steps_.clear();
        bytes_ = 0;
    }
    [[nodiscard]] bool empty() const { return steps_.empty(); }
    [[nodiscard]] std::size_t size() const { return steps_.size(); }

private:
    static std::size_t size_of(const Step& s) { return s.before ? s.before->cells.size() + s.before->items.size() : 0; }
    std::deque<Step> steps_;
    std::size_t bytes_ = 0;
};

// ---- cells ----
inline std::uint32_t ref(const State& s, std::uint32_t cell, std::uint32_t layer) {
    const std::size_t at = static_cast<std::size_t>(cell) * park_extended::cell_layout().stride + 2 * layer;
    return s.cells[at] | (static_cast<std::uint32_t>(s.cells[at + 1]) << 8);
}
inline std::uint32_t turn(const State& s, std::uint32_t cell, std::uint32_t layer) {
    const auto layout = park_extended::cell_layout();
    return s.cells[static_cast<std::size_t>(cell) * layout.stride + layout.turns + layer];
}

struct Placed {
    std::uint32_t x, z, layer, piece, turn;
};
// What must go from `now` and what must come for `then` (the same grid): from the top down, and from the ground up
struct Difference {
    std::vector<Placed> go, come;
};
inline Difference difference(const State& now, const State& then) {
    Difference out;
    const auto layout = park_extended::cell_layout();
    for (std::uint32_t c = 0; c < now.width * now.depth; ++c) {
        const std::size_t at = static_cast<std::size_t>(c) * layout.stride;
        if (std::equal(now.cells.begin() + static_cast<std::ptrdiff_t>(at), now.cells.begin() + static_cast<std::ptrdiff_t>(at + layout.stride), then.cells.begin() + static_cast<std::ptrdiff_t>(at))) {
            continue;
        }
        for (std::uint32_t k = 0; k < layout.layers; ++k) {
            const Placed a{c % now.width, c / now.width, k, ref(now, c, k), turn(now, c, k)};
            const Placed b{a.x, a.z, k, ref(then, c, k), turn(then, c, k)};
            if (a.piece == b.piece && (a.piece == 0xffff || a.turn == b.turn)) {
                continue;
            }
            if (a.piece != 0xffff) {
                out.go.push_back(a);
            }
            if (b.piece != 0xffff) {
                out.come.push_back(b);
            }
        }
    }
    std::stable_sort(out.go.begin(), out.go.end(), [](const Placed& a, const Placed& b) { return a.layer > b.layer; });
    std::stable_sort(out.come.begin(), out.come.end(), [](const Placed& a, const Placed& b) { return a.layer < b.layer; });
    return out;
}

// ---- a park in another grid ----
// A piece where it stands: its first cell, its layer and what it covers
struct Box {
    std::int32_t x, z, layer, width, depth;
    bool even = false;        // a pool or a floor: only on even cells
};
struct Resized {
    State park;
    std::int32_t dx = 0;      // how far a cell moved
    std::int32_t dz = 0;
    int pieces_cut = 0;       // pieces the new grid has no room for, and those that stood on them
    int gaps_cut = 0;         // gaps with an end on one of those
};
// The park moved by (dx, dz) cells into the new grid
inline Resized moved(const State& from, std::vector<Box> boxes, std::uint32_t version, std::uint32_t width, std::uint32_t depth, std::int32_t dx, std::int32_t dz) {
    const auto layout = park_extended::cell_layout();
    constexpr std::int32_t kNone = 0xff;
    const auto w = static_cast<std::int32_t>(from.width), nw = static_cast<std::int32_t>(width), nd = static_cast<std::int32_t>(depth);
    Resized out;
    out.dx = dx;
    out.dz = dz;
    // the lowest layer of each cell that a cut piece leaves
    std::vector<std::int32_t> cut(static_cast<std::size_t>(from.width) * from.depth, kNone);
    std::vector<std::array<std::int32_t, 3>> gone;
    std::stable_sort(boxes.begin(), boxes.end(), [](const Box& a, const Box& b) { return a.layer < b.layer; });
    const auto cell_of = [&](std::int32_t x, std::int32_t z) { return static_cast<std::size_t>(z * w + x); };
    for (const Box& b : boxes) {
        bool keep = b.x + out.dx >= 0 && b.z + out.dz >= 0 && b.x + b.width + out.dx <= nw && b.z + b.depth + out.dz <= nd;
        for (std::int32_t z = b.z; z < b.z + b.depth; ++z) {
            for (std::int32_t x = b.x; x < b.x + b.width; ++x) {
                keep = keep && cut[cell_of(x, z)] >= b.layer;
            }
        }
        if (keep) {
            continue;
        }
        ++out.pieces_cut;
        gone.push_back({b.x, b.z, b.layer});
        for (std::int32_t z = b.z; z < b.z + b.depth; ++z) {
            for (std::int32_t x = b.x; x < b.x + b.width; ++x) {
                cut[cell_of(x, z)] = std::min(cut[cell_of(x, z)], b.layer);
            }
        }
    }
    State& to = out.park;
    to = from;
    to.version = version;
    to.width = width;
    to.depth = depth;
    std::vector<std::uint8_t> empty(layout.stride, 0);
    std::fill(empty.begin(), empty.begin() + 2 * static_cast<std::ptrdiff_t>(layout.layers), std::uint8_t{0xff});
    empty[layout.used] = 1;
    to.cells.clear();
    to.cells.reserve(static_cast<std::size_t>(width) * depth * layout.stride);
    for (std::int32_t z = 0; z < nd; ++z) {
        for (std::int32_t x = 0; x < nw; ++x) {
            const std::int32_t ox = x - out.dx, oz = z - out.dz;
            if (ox < 0 || oz < 0 || ox >= w || oz >= static_cast<std::int32_t>(from.depth)) {
                to.cells.insert(to.cells.end(), empty.begin(), empty.end());
                continue;
            }
            const auto source = from.cells.begin() + static_cast<std::ptrdiff_t>(cell_of(ox, oz) * layout.stride);
            to.cells.insert(to.cells.end(), source, source + layout.stride);
            const std::int32_t low = cut[cell_of(ox, oz)];
            if (low != kNone) {
                std::uint8_t* cell = &to.cells[to.cells.size() - layout.stride];
                for (std::uint32_t k = static_cast<std::uint32_t>(low); k < layout.layers; ++k) {
                    cell[2 * k] = cell[2 * k + 1] = 0xff;
                    cell[layout.turns + k] = 0;
                }
                cell[layout.used] = static_cast<std::uint8_t>(low + 1);
            }
        }
    }
    // the gaps move with their pieces; one that lost a piece is free, and a reach past the new edge is drawn back
    for (std::size_t at = 0; at + park_extended::kItemBytes <= to.items.size(); at += park_extended::kItemBytes) {
        std::uint8_t* item = &to.items[at];
        if ((item[0xc] & 0x80) != 0) {
            continue;
        }
        for (std::size_t end = 0; end < 2; ++end) {
            const std::array<std::int32_t, 3> on = {item[end], item[4 + end], item[2 + end]};
            const auto box = std::find_if(boxes.begin(), boxes.end(), [&](const Box& b) { return b.x == on[0] && b.z == on[1] && b.layer == on[2]; });
            if (box == boxes.end() || std::find(gone.begin(), gone.end(), on) != gone.end()) {
                item[0xc] = 0x80;
                ++out.gaps_cut;
                break;
            }
            const std::int32_t x = on[0] + out.dx, z = on[1] + out.dz;
            item[end] = static_cast<std::uint8_t>(x);
            item[4 + end] = static_cast<std::uint8_t>(z);
            // (what LevelEditor::adjust_gap allows, by the end's turn)
            const std::int32_t low_x = x, low_z = z, high_x = nw - x - box->width, high_z = nd - z - box->depth;
            const std::int32_t room[4][2] = {{high_z, low_z}, {high_x, low_x}, {low_z, high_z}, {low_x, high_x}};
            for (std::size_t side = 0; side < 2; ++side) {
                std::uint8_t& reach = item[8 + 2 * side + end];
                reach = static_cast<std::uint8_t>(std::min<std::int32_t>(reach, room[item[6 + end] & 3][side]));
            }
        }
    }
    return out;
}
// The park in the middle of the new grid. One with a pool or a floor moves by even steps, a cell off the middle where it must: to the side that loses fewer pieces
inline Resized resized(const State& from, const std::vector<Box>& boxes, std::uint32_t version, std::uint32_t width, std::uint32_t depth) {
    const auto half = [](std::uint32_t v) { return static_cast<std::int32_t>(v >> 1); };
    const std::int32_t dx = half(width) - half(from.width), dz = half(depth) - half(from.depth);
    const bool even = std::any_of(boxes.begin(), boxes.end(), [](const Box& b) { return b.even; });
    const auto steps = [even](std::int32_t by) { return even && (by & 1) != 0 ? std::vector<std::int32_t>{by - 1, by + 1} : std::vector<std::int32_t>{by}; };
    std::optional<Resized> best;
    for (const std::int32_t x : steps(dx)) {
        for (const std::int32_t z : steps(dz)) {
            Resized one = moved(from, boxes, version, width, depth, x, z);
            if (!best || one.pieces_cut < best->pieces_cut) {
                best = std::move(one);
            }
        }
    }
    return *best;
}

}  // namespace opentony::runtime::park_history
