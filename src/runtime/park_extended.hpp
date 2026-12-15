// The THPSource2 park editor (host_options park_unlimited, plans leveleditor.md L2-L6): what differs from retail's editor, in one place. Off (every gate and
// scenario), each answer is retail's.
#pragma once

#include "guest_view.hpp"
#include "host_options.hpp"
#include "park_format.hpp"

#include <cstdint>
#include <utility>

namespace opentony::runtime::park_extended {

inline bool on() { return host_options().park_unlimited; }

// The bytes of a guest buffer that holds a park image: retail's 0x1e00, or room for the largest park in THPSource2's format
inline std::uint32_t image_bytes() { return on() ? park_format::kImageCapacity : 0x1e00u; }

// The editor's cell as the generator keeps it (retail: 0x10 bytes, five u16 piece slots at +0, five turns at +0xa, the layers used at +0xf)
struct CellLayout {
    std::uint32_t stride;
    std::uint32_t layers;
    std::uint32_t turns;
    std::uint32_t used;
};
inline CellLayout cell_layout() { return {0x10, 5, 0xa, 0xf}; }

// ---- park sizes ----
// Retail's five (the size index, "version", into kVersionTable 0x005283a4: 16x16, 24x24, 30x30, 30x18, 60x6) and THPSource2's two: 5 = 60x60, 6 = 100x100. Their
// world files (SkEd<t>_W6, _W7) are made from the 30x30 one by the file backend (park_walls.hpp); the tables retail keeps per size (fog, the memory budget,
// the bar's limits) are read at the 30x30 row for them (table_size).
inline constexpr std::uint32_t kRetailSizes = 5;
inline constexpr std::uint32_t kExtendedSizes = 7;
inline constexpr std::uint32_t kMaxWidth = 100;
inline constexpr std::uint32_t kMaxDepth = 100;
inline std::uint32_t size_count() { return on() ? kExtendedSizes : kRetailSizes; }
// the width and depth of size `index`: kVersionTable's row, or THPSource2's
inline std::pair<std::uint32_t, std::uint32_t> grid_size(const RetailMemory& m, std::uint32_t index) {
    if (on() && index == 5) {
        return {60, 60};
    }
    if (on() && index == 6) {
        return {100, 100};
    }
    return {guest::read_scalar<std::uint32_t>(m, 0x005283a4 + index * 8), guest::read_scalar<std::uint32_t>(m, 0x005283a4 + 4 + index * 8)};
}
// the row of retail's per-size tables a size reads
inline std::uint32_t table_size(std::uint32_t index) { return on() && index >= kRetailSizes && index < kExtendedSizes ? 2u : index; }
// how much further the fog reaches than at table_size (percent): the bigger parks are seen across
inline std::int32_t fog_percent(std::uint32_t index) { return !on() ? 100 : (index == 5 ? 150 : (index == 6 ? 200 : 100)); }
// the size menu's texts for THPSource2's sizes (retail's five are its own: "16 by 16" .. "60 by 6")
inline constexpr const char* kSizeTexts[2] = {"60 by 60", "100 by 100"};

}  // namespace opentony::runtime::park_extended
