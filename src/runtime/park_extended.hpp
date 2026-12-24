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

// ---- layers ----
// The editor's cell as the generator keeps it (retail: 0x10 bytes, five u16 piece slots at +0, five turns at +0xa, the layers used at +0xf; extended: ten layers).
// The rows of cells (kRows, FloorTab) and the two maps of pieces (OutModelMap, FloorModelMap: a pointer a layer) are read and written through these only: a number
// 5, 0x10, 0x14 or 0xf of a cell anywhere else is a mistake.
struct CellLayout {
    std::uint32_t stride;
    std::uint32_t layers;
    std::uint32_t turns;
    std::uint32_t used;
};
inline CellLayout cell_layout() { return on() ? CellLayout{0x20, 10, 0x14, 0x1f} : CellLayout{0x10, 5, 0xa, 0xf}; }
inline std::uint32_t layers() { return cell_layout().layers; }
// a cell's byte offset in its row, and the address of its piece slot and turn on a layer, and of its count of layers used (`row`: the row's address)
inline std::uint32_t cell_at(std::uint32_t row, std::uint32_t x) { return row + x * cell_layout().stride; }
inline std::uint32_t ref_at(std::uint32_t row, std::uint32_t x, std::uint32_t layer) { return cell_at(row, x) + 2 * layer; }
inline std::uint32_t turn_at(std::uint32_t row, std::uint32_t x, std::uint32_t layer) { return cell_at(row, x) + cell_layout().turns + layer; }
inline std::uint32_t used_at(std::uint32_t row, std::uint32_t x) { return cell_at(row, x) + cell_layout().used; }
// the bytes a cell takes in a map of pieces, and the address of its pointer on a layer
inline std::uint32_t map_stride() { return 4 * layers(); }
inline std::uint32_t map_at(std::uint32_t row, std::uint32_t x, std::uint32_t layer) { return row + x * map_stride() + 4 * layer; }
// The layers a piece `height` tall on `layer` writes: retail does not look (a tall piece on the top layer spills into the next cell), the extended editor stops at the top.
inline std::int32_t clip_height(std::int32_t layer, std::int32_t height) {
    const std::int32_t room = static_cast<std::int32_t>(layers()) - layer;
    return on() && height > room ? room : height;
}
// The row of retail's five-row tables of fill pieces (kSpecialA to C) a layer reads. Row 0 is the ground, rows 1 to 4 hold one and the same piece: a flat top, set at its
// layer's height like any piece. The layers above are filled with it too.
inline std::uint32_t fill_row(std::uint32_t layer) { return layer < 5 ? layer : 4; }


// ---- gaps ----
// The item records (0x2c bytes, kItems) a park has: retail's ten "Gap n", or 32.
inline constexpr std::uint32_t kRetailItems = 10;
inline constexpr std::uint32_t kItemBytes = 0x2c;
inline std::uint32_t item_records() { return on() ? 32u : kRetailItems; }
// The gap list a park is played with (ActiveGapDefinitionTable points at it; 0x2c bytes a row: +0 kind, +4 id, +6 points, +8 name): retail's in the image, 16 rows and the
// end (id 0xffff), or the extended editor's in the Kits' scratch window (free from 0x7ff09000 to 0x7ff0a000), a row an item and the end.
inline constexpr std::uint32_t kRetailGapRows = 0x005283d0;
inline constexpr std::uint32_t kGapRows = 0x7ff09000;
inline constexpr std::uint32_t kFirstGapId = 0xa8c;
inline std::uint32_t gap_rows() { return on() ? kGapRows : kRetailGapRows; }
// the ids and the end of the extended editor's list, written once (LevelGen::build_nodes fills in the rows of the gaps there are)
inline void make_gap_rows(RetailMemory& m) {
    const std::uint32_t end = kGapRows + kItemBytes * item_records();
    if (!on() || guest::read_scalar<std::uint16_t>(m, end + 4) == 0xffff) {
        return;
    }
    m.fill(kGapRows, 0, kItemBytes * (item_records() + 1));
    for (std::uint32_t i = 0; i < item_records(); ++i) {
        guest::write_scalar<std::uint16_t>(m, kGapRows + kItemBytes * i, 1);
        guest::write_scalar<std::uint16_t>(m, kGapRows + kItemBytes * i + 4, static_cast<std::uint16_t>(kFirstGapId + i));
    }
    guest::write_scalar<std::uint16_t>(m, end + 4, 0xffff);
}
// a gap's name in that list (the statistics follow a trick's name only into the memory they know)
inline bool in_gap_rows(std::uint32_t at) { return on() && at >= kGapRows && at < kGapRows + kItemBytes * item_records(); }

// ---- park sizes ----
// Retail's five (the size index, "version", into kVersionTable 0x005283a4: 16x16, 24x24, 30x30, 30x18, 60x6) and THPSource2's two: 5 = 60x60, 6 = 100x100. Their
// world files (SkEd<t>_W6, _W7) are made from the 30x30 one by the file backend (park_walls.hpp); the tables retail keeps per size (fog, the memory budget,
// the bar's limits) are read at the 30x30 row for them (table_size).
inline constexpr std::uint32_t kRetailSizes = 5;
inline constexpr std::uint32_t kExtendedSizes = 7;
inline constexpr std::uint32_t kMaxObjects = 40000;       // a park's pieces, tops and surroundings: past it nothing more is placed (LevelGen::zone_room)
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
