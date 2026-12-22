// Tests only: an overlay and an exe with goal tables where SLUS_014.85 has them, every text and number made up here (thps4_goals_test.cpp, launcher_core_test.cpp).
#pragma once

#include "thps4_goals.hpp"

#include <string>

namespace opentony::runtime::thps4::fixture {

constexpr std::uint32_t kExeBase = 0x80010000 - 0x800;
constexpr std::uint32_t kTables[kLevels] = {0x85b0, 0x9080, 0x9904, 0xa258, 0xac18, 0xb490, 0xbd00, 0xc1d0};

struct Disc {
    std::vector<std::uint8_t> overlay, exe;

    static void put(std::vector<std::uint8_t>& file, std::size_t at, std::uint32_t v, int bytes = 4) {
        for (int k = 0; k < bytes; ++k) {
            file[at + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(v >> (8 * k));
        }
    }
    static void text(std::vector<std::uint8_t>& file, std::size_t at, const std::string& t) {
        for (std::size_t k = 0; k <= t.size(); ++k) {
            file[at + k] = k < t.size() ? static_cast<std::uint8_t>(t[k]) : 0;
        }
    }
    void exe_word(std::uint32_t address, std::uint32_t v, int bytes = 4) { put(exe, address - kExeBase, v, bytes); }
    // field `offset` of a goal's row
    void row(std::size_t level, std::size_t goal, std::size_t offset, std::uint32_t v) { put(overlay, kTables[level] + goal * 0x2c + offset, v); }
};

inline Disc disc() {
    Disc d;
    d.overlay.assign(0xd000, 0);
    d.exe.assign(0x800d9d20 - kExeBase, 0);
    d.text(d.overlay, 0x100, "NOUN");
    d.text(d.overlay, 0x110, "HUD\n[%d,000]");
    d.text(d.overlay, 0x130, "A GOAL");
    d.text(d.overlay, 0x140, "DO IT\nWITH ^^|A^^|");
    for (std::size_t k = 0; k < kLevels; ++k) {
        for (std::size_t g = 0; g < kRows; ++g) {
            const bool empty = k + 1 == kLevels;
            d.row(k, g, 0, empty ? 8 : static_cast<std::uint32_t>(g % 8));
            d.row(k, g, 4, static_cast<std::uint32_t>(g));
            d.row(k, g, 8, empty ? 0 : 0x100);
            d.row(k, g, 0xc, 1);
            d.row(k, g, 0x10, empty ? 0 : 0x110);
            d.row(k, g, 0x14, empty ? 0 : 0x130);
            d.row(k, g, 0x18, static_cast<std::uint32_t>(g % 2));
            d.row(k, g, 0x1c, empty ? 0 : 0x140);
            d.row(k, g, 0x20, static_cast<std::uint32_t>(30 + g));
            d.row(k, g, 0x24, 0xffffffffu);
            d.row(k, g, 0x28, static_cast<std::uint32_t>(1u << g) >> 1);
        }
    }
    d.row(1, 3, 0, 10);            // a set of four gaps: the noun's word is a count
    d.row(1, 3, 4, 2100);
    d.row(1, 3, 8, 4);
    d.row(1, 4, 0, 11);            // a combo's score, the second target, for a skater
    d.row(1, 4, 4, 1);
    d.row(1, 4, 0x24, 6);
    d.row(1, 5, 0x24, 0xfffffffeu);
    static constexpr const char* kWorlds[kLevels] = {"a1col_T", "a2sfp_T", "a3alc_T", "a5und_T", "a6shp_T", "a7kon_T", "a8lon_T", "a9xxx_T"};
    constexpr std::uint32_t kText = 0x80020000;
    for (std::uint32_t k = 0; k < kLevels; ++k) {
        d.text(d.exe, kText - kExeBase + 0x40 * k, "Place " + std::to_string(k));
        d.text(d.exe, kText - kExeBase + 0x40 * k + 0x20, kWorlds[k]);
        const std::uint32_t row = 0x800bb668 + 0x68 * k;
        d.exe_word(row, kText + 0x40 * k);
        d.exe_word(row + 0x10, kText + 0x40 * k + 0x20);
        d.exe_word(row + 0x28, 3 * k);
        d.exe_word(row + 0x2c, k / 2);
        d.exe_word(row + 0x5c, 1000 * (k + 1));
        d.exe_word(row + 0x60, 1000 * (k + 1) + 999);
        d.exe_word(0x800b43f0 + 4 * k, k + 1);   // (the eighth word is not the table's)
    }
    d.text(d.exe, 0x800b66f0 - kExeBase, "GO\nPLAY");
    for (std::uint32_t r = 0; r < kDifficulties; ++r) {
        for (std::uint32_t k = 0; k < 8; ++k) {
            d.exe_word(0x800bb468 + 32 * r + 4 * k, 1 + 100 * r + k);
        }
        for (std::uint32_t k = 0; k < 3; ++k) {
            d.exe_word(0x800bb568 + 12 * r + 4 * k, 2 + 100 * r + k);
            d.exe_word(0x800c4c28 + 3 * r + k, 9 + 10 * r - k, 1);
        }
        for (std::uint32_t k = 0; k < 5; ++k) {
            d.exe_word(0x800bb5c8 + 20 * r + 4 * k, 3 + 100 * r + k);
        }
        d.exe_word(0x800d9d10 + 2 * r, 20 + r, 1);
        d.exe_word(0x800d9d11 + 2 * r, 1 + r, 1);
    }
    return d;
}

}  // namespace opentony::runtime::thps4::fixture
