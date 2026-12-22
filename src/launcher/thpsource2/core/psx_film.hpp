// The films of the imported PSX discs (plans PSXAssets.md A13; docs/PSX_ASSETS.md "Films"): films\*.str, 2336-byte sectors with MDEC pictures between XA sound
// sectors (runtime/xa_audio.hpp). Every picture is whole in itself, so any can be shown at once. The files are data from a disc: nothing in them is trusted, a
// damaged picture or sector is left out. Portable, tested in launcher_core_test.cpp.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "runtime/xa_audio.hpp"

namespace thpsource2::psx {

// One decoded picture, planar 4:2:0 in full range (JPEG's, as the MDEC works). The planes are whole macroblocks: `stride` is the width rounded up to 16
struct Picture {
    int width = 0, height = 0;
    int stride = 0;
    std::vector<std::uint8_t> y, cb, cr;
};

// The bitstream of one picture (its sectors' data put together), version 2. False when it is damaged or not one
[[nodiscard]] bool decode_picture(const std::uint8_t* data, std::size_t size, int width, int height, Picture& out);

// 8-bit R, G, B, A(255), width * 4 bytes a row
void to_rgba(const Picture& picture, std::vector<std::uint8_t>& rgba);

class Film {
public:
    // Reads the whole file once for the list of its pictures and sound sectors
    [[nodiscard]] bool open(const std::filesystem::path& path, std::string& error);

    int width = 0, height = 0;
    opentony::runtime::xa::Format sound;   // rate 0: silent

    [[nodiscard]] std::size_t pictures() const { return pictures_.size(); }
    // When picture `k` comes up, in seconds. The discs play films at twice the normal speed, 150 sectors a second, and both the picture and the sound come off the
    // disc as they are needed: a sector's place is its time
    [[nodiscard]] double starts(std::size_t k) const;
    [[nodiscard]] double seconds() const { return seconds_; }
    [[nodiscard]] bool picture(std::size_t k, Picture& out);

    [[nodiscard]] std::size_t sound_sectors() const { return sound_.size(); }
    // Appends sound sector `k`; take them in order (after a jump: reset_sound)
    bool sound_sector(std::size_t k, std::vector<std::int16_t>& out);
    void reset_sound() { decoder_.reset(); }

    // One picture from about `part` (0..1) of the file, without reading the rest (the tiles)
    [[nodiscard]] static bool peek(const std::filesystem::path& path, double part, Picture& out);

private:
    struct Entry {
        std::uint32_t first = 0;    // sector it starts at
        std::uint32_t chunk = 0;    // its first place in chunks_
        std::uint32_t count = 0;
    };
    bool read_sector(std::uint32_t sector, std::uint8_t* out);
    std::ifstream file_;
    std::vector<Entry> pictures_;
    std::vector<std::uint32_t> chunks_;   // the sectors of every picture, in order
    std::vector<std::uint32_t> sound_;
    double seconds_ = 0.0;
    opentony::runtime::xa::Decoder decoder_;
};

}  // namespace thpsource2::psx
