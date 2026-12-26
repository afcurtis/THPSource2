// THPSource2 launcher: read-only CHD v5 (MAME's compressed disc image), for importing the THPS3 / THPS4 levels from the player's PSX disc
// (plans THPS3+4.md L4) and THPS1's from the Dreamcast one (dreamcastTHPS1.md D1). The compressed hunk map, hunks stored plain, as a copy of another hunk, or packed with zlib/deflate, LZMA, or the CD codecs
// cdzl/cdlz (the 2352-byte sector data and the 96-byte subcode packed apart; only the sector data is unpacked, the subcode reads as zeros) and
// cdfl (the sectors as FLAC sound). A GD-ROM's track table. No parent images: such a hunk fails with the reason. Written from the format as libchdr (BSD-3) reads it; nothing from MAME's source.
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
    ~ChdFile();
    static bool is_chd(const std::filesystem::path& path);
    static std::unique_ptr<ChdFile> open(const std::filesystem::path& path, std::string& error);

    std::uint64_t logical_bytes() const { return logical_bytes_; }
    std::uint32_t hunk_bytes() const { return hunk_bytes_; }
    std::uint32_t unit_bytes() const { return unit_bytes_; }   // a CD's frame: 2448 (2352 sector + 96 subcode)
    std::uint32_t hunk_count() const { return static_cast<std::uint32_t>(map_.size()); }

    // A GD-ROM's tracks (its CHGD records); empty for any other disc
    struct Track {
        bool data = false;
        std::uint32_t lba = 0;       // its first sector on the disc
        std::uint32_t frame = 0;     // the same in the CHD, where each track is rounded up to four frames
        std::uint32_t sectors = 0;   // up to the next track
        std::uint32_t data_offset = 0;   // the 2048 bytes in a frame
    };
    const std::vector<Track>& gd_tracks() const { return gd_tracks_; }

    // `size` bytes from logical offset `at` (hunks unpacked as needed; the last one is kept, and a read that goes straight on has
    // the next ones unpacked on the other cores meanwhile); one thread at a time; false with error() set when a hunk cannot be read
    bool read(std::uint64_t at, std::uint8_t* out, std::size_t size);
    bool read_hunk(std::uint32_t hunk, std::vector<std::uint8_t>& out);
    bool is_flac(std::uint32_t hunk) const;   // packed as sound (cdfl)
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
    void read_gd_tracks(std::uint64_t at);
    // A hunk on its way: load() reads it from the file (the caller's thread only), decode() unpacks and checks it (any thread)
    struct Packed {
        std::uint32_t hunk = 0;   // the one it is a copy of, if it is
        MapEntry entry;
        std::vector<std::uint8_t> bytes;
    };
    bool load(std::uint32_t hunk, Packed& packed, std::string& error);
    bool decode(Packed& packed, std::vector<std::uint8_t>& out, std::string& error) const;
    bool unpack(std::uint32_t codec, const std::vector<std::uint8_t>& in, std::vector<std::uint8_t>& out, std::string& error) const;
    class Ahead;
    bool next_hunk(std::uint32_t hunk);   // `hunk` into cache_

    std::ifstream file_;
    std::uint32_t codecs_[4] = {};
    std::uint64_t logical_bytes_ = 0;
    std::uint32_t hunk_bytes_ = 0, unit_bytes_ = 0;
    std::vector<MapEntry> map_;
    std::vector<Track> gd_tracks_;
    std::vector<std::uint8_t> cache_;
    std::uint32_t cached_ = 0xffffffffu;
    std::uint32_t last_ = 0xffffffffu;   // the hunk read before, and how many in a row led to it
    std::uint32_t run_ = 0;
    std::string error_;
    std::unique_ptr<Ahead> ahead_;   // made by the first long read; last, so its threads end before what they read
};

}  // namespace thpsource2
