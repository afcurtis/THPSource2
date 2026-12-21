// THPSource2 launcher: the THPS3 / THPS4 PS1 discs' CD.HED + CD.WAD, and the import of their levels into Data\Imported (plans THPS3+4.md L4).
// CD.HED: 12-byte entries {u32 name hash, u32 byte offset into CD.WAD, u32 size}, little-endian, ended by a zero word; names are only hashed
// (neversoft_name_hash). The disc is known by SYSTEM.CNF's boot name: SLUS_014.19 THPS3, SLUS_014.85 THPS4 (USA only); any other is refused.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace thpsource2 {

class DiscImage;

// The rotating CRC of the lower-cased name (start 0xffffffff, poly 0xedb88320, no final xor)
std::uint32_t neversoft_name_hash(std::string_view name);

class NeversoftWad {
public:
    struct Entry {
        std::uint32_t hash = 0, offset = 0, size = 0;
    };
    // CD.HED and CD.WAD of the image's root
    static std::unique_ptr<NeversoftWad> open(DiscImage& image, std::string& error);
    const std::vector<Entry>& entries() const { return entries_; }
    std::optional<Entry> find(std::string_view name) const;
    bool read(const Entry& entry, std::vector<std::uint8_t>& out);

private:
    explicit NeversoftWad(DiscImage& image) : image_(image) {}
    DiscImage& image_;
    std::uint32_t wad_extent_ = 0, wad_size_ = 0;
    std::vector<Entry> entries_;
};

// The level set a PS1 disc holds: runtime/level_set.hpp's kThps3 / kThps4, or 0 with `error` the reason ("this is THPS2's PS1 disc", "not a THPS3 or
// THPS4 USA PS1 disc (SLES_...)"); `boot` gets SYSTEM.CNF's boot file when there is one
int ps1_disc_level_set(DiscImage& image, std::string& boot, std::string& error);

struct LevelImport {
    int set = 0;                       // kThps3 / kThps4
    std::string folder;                // "THPS3" / "THPS4"
    std::string boot;                  // "SLUS_014.19"
    std::vector<std::string> files;    // written, lower case
    std::uint64_t bytes = 0;
};

// Reads the image (.chd, .bin/.cue, .iso), and writes every level's one-player files (runtime/level_set.hpp imported_files) to
// `imported_root`/<THPS3|THPS4>/ under their own lower-case names, through a folder beside it that replaces the old one only when all are written,
// with manifest.ini ([disc] boot, image, game; [files] name = size sha256). `progress` gets (bytes done, bytes in all) and may stop it.
bool import_ps1_levels(const std::filesystem::path& image, const std::filesystem::path& imported_root, LevelImport& result,
                       const std::function<bool(std::uint64_t, std::uint64_t)>& progress, std::string& error);

}  // namespace thpsource2
