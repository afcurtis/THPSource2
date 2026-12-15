// THPSource2's own park file (docs/CUSTOM_PARKS.md, "The park file"): the editor's park with the park editor extended (host_options park_unlimited) is
// saved in it and read back; a retail park (magic 0x4e25 or 0x4e24) still loads. Pure bytes here: LevelGen::parse_buffer and serialize_buffer move a park
// between this and the game's cells.
//
// The file: "THP2PRKX", u16 format version, u16 kind (1 a park), u32 0, then chunks as PNG's (u32 type, u32 length, data, u32 CRC-32 of type and data),
// little endian, to an "END " chunk. A chunk whose type starts with an upper-case letter must be understood; others are skipped.
//   GRID  u8 size index, u8 theme, u16 width, u16 depth, u16 0, then width*depth cells (row by row): u8 layers used (the game's +0xf), u8 layers stored n,
//         then n times u16 piece (its position in the list of listed pieces, 0xffff none) and u8 turn (0..3)
//   GAPS  u16 count, u16 record size (0x24), then the records as a retail .prk keeps them
//   HISC  the eight score records (8 bytes: three initials, 0, a u32 score)
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace opentony::runtime::park_format {

inline constexpr std::array<std::uint8_t, 8> kMagic = {'T', 'H', 'P', '2', 'P', 'R', 'K', 'X'};
inline constexpr std::uint16_t kVersion = 1;
inline constexpr std::uint16_t kKindPark = 1;
inline constexpr std::size_t kHeaderBytes = 16;
inline constexpr std::size_t kGapBytes = 0x24;
inline constexpr std::size_t kScoreBytes = 64;
inline constexpr std::size_t kMaxLayersStored = 16;       // a cell holds at most this many in the file
inline constexpr std::size_t kMaxGaps = 255;
inline constexpr std::size_t kMaxCells = 256 * 256;

// The guest buffers that hold a park image in the extended editor (retail's are 0x1e00): room for the largest park the editor makes, every layer of every cell
// stored (park_format_test checks it against image_bytes).
inline constexpr std::uint32_t kImageCapacity = 0x50000;

struct Layer {
    std::uint16_t piece = 0xffff;
    std::uint8_t turn = 0;
};

struct Cell {
    std::uint8_t used = 1;
    std::vector<Layer> layers;      // the file keeps them up to the last that holds a piece or a turn; the rest read as empty
};

struct Park {
    std::uint8_t size_index = 0;
    std::uint8_t theme = 0;
    std::uint16_t width = 0;
    std::uint16_t depth = 0;
    std::vector<Cell> cells;        // width * depth, row by row
    std::vector<std::array<std::uint8_t, kGapBytes>> gaps;
    std::array<std::uint8_t, kScoreBytes> scores{};
};

std::uint32_t crc32(const std::uint8_t* data, std::size_t size, std::uint32_t crc = 0);

// the first bytes are this format's magic
bool is_park(const std::uint8_t* data, std::size_t size);

std::vector<std::uint8_t> encode(const Park& park);

// The park, or nothing with the reason in `error`. Every chunk's CRC is checked; a cell with more than kMaxLayersStored layers, a grid whose cell count does
// not match its width and depth, an unknown critical chunk or a missing GRID refuse the file.
std::optional<Park> decode(const std::uint8_t* data, std::size_t size, std::string* error = nullptr);

// The bytes the file takes when every cell stores `layers` layers (the most a park of that size can take)
std::size_t image_bytes(std::size_t width, std::size_t depth, std::size_t layers, std::size_t gaps);

// The length of the file from its header to the end of its END chunk, reading chunk headers through `read` (offset, bytes): 0 when it is not this format, or
// the chunks run past `limit`
template <typename Read>
std::size_t file_length(Read read, std::size_t limit) {
    std::array<std::uint8_t, kHeaderBytes> header{};
    if (limit < kHeaderBytes) {
        return 0;
    }
    read(0, header.data(), header.size());
    if (!is_park(header.data(), header.size())) {
        return 0;
    }
    std::size_t at = kHeaderBytes;
    for (;;) {
        std::array<std::uint8_t, 8> chunk{};
        if (at + 12 > limit) {
            return 0;
        }
        read(at, chunk.data(), chunk.size());
        const std::uint32_t length = chunk[4] | (chunk[5] << 8) | (chunk[6] << 16) | (static_cast<std::uint32_t>(chunk[7]) << 24);
        if (length > limit || at + 12 + length > limit) {
            return 0;
        }
        at += 12 + length;
        if (chunk[0] == 'E' && chunk[1] == 'N' && chunk[2] == 'D' && chunk[3] == ' ') {
            return at;
        }
    }
}

}  // namespace opentony::runtime::park_format
