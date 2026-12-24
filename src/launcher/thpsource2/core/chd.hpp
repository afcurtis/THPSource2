// THPSource2 launcher: read-only CHD v5 (MAME's compressed disc image), for importing the THPS3 / THPS4 levels from the player's PSX disc
// (plans THPS3+4.md L4). The compressed hunk map, hunks stored plain, as a copy of another hunk, or packed with zlib/deflate, LZMA, or the CD codecs
// cdzl/cdlz (the 2352-byte sector data and the 96-byte subcode packed apart; only the sector data is unpacked, the subcode reads as zeros). No
// parent images, no FLAC (cdfl): such a hunk fails with the reason. Written from the format as libchdr (BSD-3) reads it; nothing from MAME's source.
#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace thpsource2 {

class ChdFile {
public:
    static bool is_chd(const std::filesystem::path& path);
    static std::unique_ptr<ChdFile> open(const std::filesystem::path& path, std::string& error);

    std::uint64_t logical_bytes() const { return logical_bytes_; }
    std::uint32_t hunk_bytes() const { return hunk_bytes_; }
    std::uint32_t unit_bytes() const { return unit_bytes_; }   // a CD's frame: 2448 (2352 sector + 96 subcode)
    std::uint32_t hunk_count() const { return static_cast<std::uint32_t>(map_.size()); }

    // `size` bytes from logical offset `at` (hunks unpacked as needed; the last one is kept); false with error() set when a hunk cannot be read
    bool read(std::uint64_t at, std::uint8_t* out, std::size_t size);
    bool read_hunk(std::uint32_t hunk, std::vector<std::uint8_t>& out);
    const std::string& error() const { return error_; }

    // CRC-16/CCITT (poly 0x1021, start 0xffff), the map's and each hunk's check
    static std::uint16_t crc16(const std::uint8_t* data, std::size_t size);

private:
    struct MapEntry {
        std::uint8_t type = 0;      // 0..3 the header's codec k, 4 plain, 5 a copy of hunk `offset`, 6 the parent's (unsupported), 7 zeros, 8 plain with no CRC (an uncompressed CHD)
        std::uint32_t length = 0;   // bytes in the file
        std::uint64_t offset = 0;
        std::uint16_t crc = 0;
    };
    bool decode_map(std::uint64_t map_offset);
    bool unpack(std::uint32_t codec, const std::vector<std::uint8_t>& in, std::vector<std::uint8_t>& out);

    std::ifstream file_;
    std::uint32_t codecs_[4] = {};
    std::uint64_t logical_bytes_ = 0;
    std::uint32_t hunk_bytes_ = 0, unit_bytes_ = 0;
    std::vector<MapEntry> map_;
    std::vector<std::uint8_t> cache_;
    std::uint32_t cached_ = 0xffffffffu;
    std::string error_;
};

}  // namespace thpsource2
