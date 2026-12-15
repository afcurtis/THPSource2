// The surroundings of a park larger than retail's (plans leveleditor.md L3). Each theme has a world file per size, SkEd<theme>_W<size+1>.PSX: a ring of wall
// and fence pieces around the grid and a roof or sky piece over it, one object per model. The sizes THPSource2 adds have none, so their file is made from the
// 30x30 one (W3, half width 5100): the ring is laid along the longer edges and the middle pieces tiled across, by whole copies of the 30x30 layout.
//
// A copy (i, j) of the n x n copies sits at centre (c_i, c_j); an object is an edge object on an axis when it is at least 0.9 of the half width out on it, and an
// edge object is kept only in the copies on that edge (a corner piece in the corner copy alone). Where copies overlap (100 cells is not a multiple of 30), the
// later copy's pieces sit a few units further out (edges) or up (middle), so two coplanar faces never fight. Every object gets its own copy of its model (the
// generator's zone packet pairs object j with model j, LevelGen::create_zone_packet).
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace opentony::runtime::park_walls {

// The PSX `source` (the 30x30 world, half width `half`) laid out for a park of half width `new_half`; nothing (and the reason) when it is not a PSX this reads
std::optional<std::vector<std::uint8_t>> expand(const std::vector<std::uint8_t>& source, std::int32_t half, std::int32_t new_half, std::string* error = nullptr);

}  // namespace opentony::runtime::park_walls
