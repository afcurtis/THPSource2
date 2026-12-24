// Ten layers a cell with the extended park editor, five without it (park_extended.hpp, cell_layout): the park generator's cells, maps, fill pieces, placing and taking away
// up to the last layer, the park file, and a retail park read into the wider cells.
#include "gen_objs.hpp"
#include "host_options.hpp"
#include "level_gen.hpp"

#include <cstdio>
#include <string>
#include <vector>

using namespace opentony::runtime;
using namespace opentony::runtime::levelgen;

namespace {

int g_failures = 0;
void expect(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what.c_str());
        ++g_failures;
    }
}

constexpr std::uint32_t kHeap = 0x10000000;
constexpr std::uint32_t kHeapBytes = 0x00800000;
constexpr std::uint32_t kSelf = 0x20000000;
constexpr std::uint32_t kModel = 0x20010000;        // a model with no vertices and no faces
constexpr std::uint32_t kSource = 0x20020000;       // the editor's row table, its cells, and the items
constexpr std::uint32_t kCells = 0x20030000;
constexpr std::uint32_t kGapItems = 0x20028000;
constexpr std::uint32_t kFile = 0x20100000;
constexpr std::uint32_t kOut = 0x20029000;
constexpr std::uint32_t kGround = 0, kTop = 1, kRiser = 2, kOpen = 3;       // piece ids, and their positions in the list

struct Park final : ServiceHost {
    RetailMemory mem;
    RetailServices svc;
    genobjs::GenObjs gen{mem, svc};
    LevelGen lg{mem, svc, gen};
    std::uint32_t next = kHeap;
    int asserts = 0;

    std::uint32_t call(const std::string& name, const std::vector<std::uint32_t>& args, const std::string&) override {
        if (name == "alloc") {
            const std::uint32_t at = next;
            next += (args[0] + 15) & ~15u;
            return at;
        }
        asserts += name == "assert" ? 1 : 0;
        return 0;
    }
    [[nodiscard]] std::uint32_t row(std::uint32_t z) { return mem.u32(mem.u32(kRows) + 4 * z); }
    [[nodiscard]] std::uint32_t floor(std::uint32_t z) { return mem.u32(mem.u32(kSelf) + 4 * z); }
    [[nodiscard]] std::uint32_t map(std::uint32_t x, std::uint32_t z, std::uint32_t layer) {
        return mem.u32(park_extended::map_at(mem.u32(mem.u32(kSelf + 0x2348) + 4 * z), x, layer));
    }

    explicit Park(bool extended) {
        host_options().park_unlimited = extended;
        svc.attach(this);
        mem.add_region(0x00518000, 0x60000);
        mem.add_region(kHeap, kHeapBytes);
        mem.add_region(kSelf, 0x200000);
        // the piece tables: ids 0 to 3 in every theme, listed in that order
        for (std::uint32_t i = 0; i < 4; ++i) {
            for (std::uint32_t t = 0; t < 4; ++t) {
                mem.set8(0x00528820 + 0x25 * i + t, static_cast<std::uint8_t>(i));
            }
            mem.set8(0x0052a0c0 + i, static_cast<std::uint8_t>(i));
        }
        for (std::uint32_t t = 0; t < 4; ++t) {
            mem.set8(0x00528820 + 0x25 * 4 + t, 0xff);
        }
        mem.set8(0x0052a0c0 + 4, 0xfe);
        mem.set32(kSpecialA, kGround);
        for (std::uint32_t i = 1; i < 5; ++i) {
            mem.set32(kSpecialA + 4 * i, kTop);
        }
        for (std::uint32_t i = 0; i < 5; ++i) {       // (the merged tops: ids nothing else has)
            mem.set32(kSpecialB + 4 * i, 0x40);
            mem.set32(kSpecialC + 4 * i, 0x41);
        }
        for (const std::uint32_t at : {kStartTypes, kStartTypes + 4, kHorseType}) {
            mem.set32(at, 0x7f);
        }
        for (std::uint32_t i = 0; i < 4; ++i) {
            const std::uint32_t in = kSelf + 0x18 + 0x24 * i;
            mem.set32(in + 4, kModel);
            mem.set8(in + 8, static_cast<std::uint8_t>(i));
            mem.set8(in + 9, i == kRiser ? 0x10 : 0);
            for (const std::uint32_t size : {0xau, 0xbu, 0xcu, 0xdu}) {
                mem.set8(in + size, 1);
            }
        }
        // retail's first size, 16 x 16
        mem.set32(kVersionTable, 16);
        mem.set32(kVersionTable + 4, 16);
        mem.set32(kGridW, 16);
        mem.set32(kGridD, 16);
        mem.set32(kRowsSource, kSource);
        mem.set32(kSource, kCells);
        mem.set32(kItemsSource, kGapItems);
        lg.alloc_maps(kSelf);
        lg.init_statics(1);
    }
};

void stack(bool extended) {
    Park p(extended);
    const std::string who = extended ? "extended: " : "retail: ";
    const std::uint32_t layers = park_extended::layers();
    expect(layers == (extended ? 10u : 5u), who + "layers a cell");
    expect(p.row(1) - p.row(0) == 16 * (extended ? 0x20u : 0x10u), who + "a row of cells");
    // risers up to the last layer but one, an open piece on the last
    for (std::uint32_t k = 0; k < layers; ++k) {
        p.lg.place_piece(kSelf, 4, 6, k, k & 3, k + 1 < layers ? kRiser : kOpen);
        p.mem.set8(park_extended::used_at(p.row(6), 4), static_cast<std::uint8_t>(k + 1));       // (the cursor keeps the count)
    }
    for (std::uint32_t k = 0; k < layers; ++k) {
        expect(p.mem.u16(park_extended::ref_at(p.row(6), 4, k)) == (k + 1 < layers ? kRiser : kOpen), who + "the cell's piece on layer " + std::to_string(k));
        expect(p.mem.u8(park_extended::turn_at(p.row(6), 4, k)) == (k & 3), who + "its turn");
        expect(p.map(4, 6, k) != 0 && p.map(3, 6, k) == 0 && p.map(5, 6, k) == 0, who + "the map of pieces");
        expect(p.mem.u16(park_extended::ref_at(p.row(6), 5, k)) == 0xffff && p.mem.u16(park_extended::ref_at(p.row(6), 3, k)) == 0xffff, who + "the cells beside it");
    }
    // the floor: under the stack the ground, on its top layer the flat top, nothing between
    p.lg.build_floor_table(kSelf);
    for (std::uint32_t k = 0; k < layers; ++k) {
        const std::uint32_t want = k == 0 ? kGround : (k + 1 == layers ? kTop : 0xffff);
        expect(p.mem.u16(park_extended::ref_at(p.floor(6), 4, k)) == want || (k == 0 && p.mem.u16(park_extended::ref_at(p.floor(6), 4, k)) >= 0x40), who + "the fill on layer " + std::to_string(k));
    }
    // the file, and back
    const std::uint32_t size = p.lg.serialize_buffer(kOut);
    const std::vector<std::uint8_t> file = p.mem.bytes(p.mem.u32(kOut), size);
    p.lg.init_statics(1);
    expect(p.mem.u16(park_extended::ref_at(p.row(6), 4, 0)) == 0xffff, who + "emptied");
    p.mem.write(kFile, file);
    p.lg.parse_buffer(kFile, kOut + 8);
    p.lg.build_piece_objects(kSelf);
    expect(p.mem.u8(park_extended::used_at(p.row(6), 4)) == layers, who + "layers used after the load");
    for (std::uint32_t k = 0; k < layers; ++k) {
        expect(p.mem.u16(park_extended::ref_at(p.row(6), 4, k)) == (k + 1 < layers ? kRiser : kOpen) && p.mem.u8(park_extended::turn_at(p.row(6), 4, k)) == (k & 3) && p.map(4, 6, k) != 0,
               who + "loaded layer " + std::to_string(k));
    }
    expect(p.asserts == 0, who + "assertions");
    // taken away from the top down (the risers by force)
    for (std::uint32_t k = layers; k-- > 0;) {
        expect(p.lg.remove_top(kSelf, 4, 6, 0, 1), who + "remove layer " + std::to_string(k));
        expect(p.map(4, 6, k) == 0 && p.mem.u8(park_extended::used_at(p.row(6), 4)) == k + 1 && p.mem.u16(park_extended::ref_at(p.row(6), 4, k)) == 0xffff, who + "removed");
    }
    expect(!p.lg.remove_top(kSelf, 4, 6, 0, 1), who + "nothing left");
}

void retail_park_in_the_extended_editor() {
    std::vector<std::uint8_t> file;
    {
        Park p(false);
        for (std::uint32_t k = 0; k < 5; ++k) {
            p.lg.place_piece(kSelf, 15, 15, k, 3, k < 4 ? kRiser : kOpen);
        }
        p.mem.set8(park_extended::used_at(p.row(15), 15), 5);
        const std::uint32_t size = p.lg.serialize_buffer(kOut);
        file = p.mem.bytes(p.mem.u32(kOut), size);
        expect(file[0] == 0x25 && file[1] == 0x4e, "the option off writes retail's file");
    }
    Park p(true);
    p.mem.fill(kGapItems, 0x11, 32 * kItemBytes);
    p.mem.fill(kCells, 0x55, 16 * 16 * 0x20);       // (what the load left there)
    p.mem.write(kFile, file);
    p.lg.parse_buffer(kFile, kOut + 8);
    expect(p.mem.u8(park_extended::used_at(p.row(15), 15)) == 5 && p.mem.u8(park_extended::used_at(p.row(0), 0)) == 1, "a retail park's layers used");
    for (std::uint32_t k = 0; k < 10; ++k) {
        expect(p.mem.u16(park_extended::ref_at(p.row(15), 15, k)) == (k < 4 ? kRiser : (k == 4 ? kOpen : 0xffffu)), "a retail park's layer " + std::to_string(k));
        expect(p.mem.u16(park_extended::ref_at(p.row(0), 0, k)) == 0xffff && p.mem.u8(park_extended::turn_at(p.row(0), 0, k)) == 0, "its empty cell");
    }
    for (std::uint32_t i = 0; i < 32; ++i) {
        expect(p.mem.u8(kGapItems + i * kItemBytes + 0xc) == 0x80 && p.mem.cstring(kGapItems + i * kItemBytes + 0xd) == "Gap " + std::to_string(i + 1), "a retail park's gap " + std::to_string(i + 1));
    }
}

// The gap records: ten, or 32 with the extended editor; the file holds ten while no more are used
void gaps(bool extended) {
    Park p(extended);
    const std::string who = extended ? "extended: " : "retail: ";
    const std::uint32_t most = extended ? 32 : 10;
    p.mem.set8(kGapMarker, 1);
    const auto item = [&](std::uint32_t i) { return kGapItems + i * kItemBytes; };
    const auto stored = [&]() {
        const std::uint32_t size = p.lg.serialize_buffer(kOut);
        return p.mem.bytes(p.mem.u32(kOut), size);
    };
    const auto count = [](const std::vector<std::uint8_t>& file) {
        const auto park = park_format::decode(file.data(), file.size());
        return park ? park->gaps.size() : 0;
    };
    expect(!extended || count(stored()) == 10, who + "an empty park's records");
    for (std::uint32_t i = 0; i < most; ++i) {
        expect(p.lg.add_item(i % 16, 0, i / 16, 0xffffffff) == i && p.lg.add_item(i % 16, 0, 8 + i / 16, i) == i, who + "gap " + std::to_string(i + 1));
    }
    expect(p.lg.add_item(0, 0, 15, 0xffffffff) == 0xffffffff, who + "one more is refused");
    p.mem.set32(item(most - 1) + 0x28, 7);
    const std::vector<std::uint8_t> file = stored();
    expect(!extended || count(file) == 32, who + "a full park's records");
    const std::vector<std::uint8_t> before = p.mem.bytes(kGapItems, most * kItemBytes);
    p.lg.init_statics(1);
    p.mem.write(kFile, file);
    p.lg.parse_buffer(kFile, kOut + 8);
    bool same = p.mem.cstring(item(most - 1) + 0xd) == "Gap " + std::to_string(most);
    for (std::uint32_t i = 0; i < most; ++i) {
        for (std::uint32_t k = 0; k < 0xd; ++k) {
            same = same && p.mem.u8(item(i) + k) == before[i * kItemBytes + k];
        }
        same = same && p.mem.u32(item(i) + 0x28) == (i == most - 1 ? 7u : 0u);
    }
    expect(same, who + "saved and loaded");
    p.lg.remove_items_at((most - 1) % 16, 0, (most - 1) / 16);
    expect(!extended || count(stored()) == 31, who + "the last one taken away");
}

}  // namespace

int main() {
    gaps(false);
    gaps(true);
    stack(false);
    stack(true);
    retail_park_in_the_extended_editor();
    std::printf("park_layers_test: %s\n", g_failures == 0 ? "ok" : "FAILED");
    return g_failures == 0 ? 0 : 1;
}
