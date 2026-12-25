// THPSource2 launcher: the THPS1 / THPS3 / THPS4 PSX discs' CD.HED + CD.WAD, and the import of their levels (THPS3, THPS4: plans THPS3+4.md L4) and other assets
// (all three: core/ps1_assets.hpp, plans PSXAssets.md A1) into Data\Imported.
// CD.HED: 12-byte entries {u32 name hash, u32 byte offset into CD.WAD, u32 size}, little-endian, ended by a zero word; names are only hashed
// (neversoft_name_hash). THPS1's has the names: NUL-ended, padded to 4 bytes, then u32 offset, u32 size, ended by 0xff. The disc is known by its first level's file, whatever its region: the USA (SLUS_014.19 / 014.85),
// European (SLES_036.45 / 039.54), French (036.46 / 039.56) and German (036.47 / 039.55) discs hold the same levels, models and sounds, byte for byte.
// Their goal texts are the disc's own language, without accents.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "runtime/imported_assets.hpp"
#include "runtime/level_set.hpp"

namespace thpsource2 {

class DiscImage;

// The rotating CRC of the lower-cased name (start 0xffffffff, poly 0xedb88320, no final xor); `start` the hash of what comes before `name`
std::uint32_t neversoft_name_hash(std::string_view name, std::uint32_t start = 0xffffffffu);

class NeversoftWad {
public:
    struct Entry {
        std::uint32_t hash = 0, offset = 0, size = 0;
        std::string name = {};   // lower case; "" when the disc only has its hash (THPS3, THPS4)
    };
    // CD.HED and CD.WAD of the image's root
    static std::unique_ptr<NeversoftWad> open(DiscImage& image, std::string& error);
    // The files of the image's root as if they were in one: THPS1's Dreamcast disc has no CD.WAD (core/dreamcast_disc.hpp)
    static std::unique_ptr<NeversoftWad> of_files(DiscImage& image);
    const std::vector<Entry>& entries() const { return entries_; }
    bool named() const { return !entries_.empty() && !entries_.front().name.empty(); }   // THPS1's
    std::optional<Entry> find(std::string_view name) const;
    bool read(const Entry& entry, std::vector<std::uint8_t>& out);

private:
    explicit NeversoftWad(DiscImage& image) : image_(image) {}
    DiscImage& image_;
    std::uint32_t wad_extent_ = 0, wad_size_ = 0;
    std::vector<Entry> entries_;
};

// The level set a PSX disc holds: runtime/level_set.hpp's kThps1 (assets only: its levels are in the PC game's data) / kThps3 / kThps4, or 0 with `error` the reason ("this is THPS2's PSX disc", "not a THPS3 or
// THPS4 PSX disc (SLES_...)"); `boot` gets SYSTEM.CNF's boot file when there is one
int ps1_disc_level_set(DiscImage& image, std::string& boot, std::string& error);

// The same for a file (a .cue stands for its data track), and for THPS1's Dreamcast disc in any form, a folder too (core/dreamcast_disc.hpp): -1 when it is no PlayStation disc image at all (no image, no SYSTEM.CNF: the PC game's files
// go on to the setup's own reading), 0 a PSX disc refused with `error`, else the set; kPs1Zipped for a zip with a PSX or Dreamcast image in it (which one, the import says)
constexpr int kPs1Zipped = 100;
int ps1_image_level_set(const std::filesystem::path& path, std::string& error);
struct LevelImport {
    int set = 0;                       // kThps1 / kThps3 / kThps4
    std::string folder;                // "THPS1" / "THPS3" / "THPS4"
    std::string boot;                  // "SLUS_014.19"; the Dreamcast disc's "1ST_READ.BIN"
    std::string region;                // the Dreamcast disc's, "Europe" ("" for a PSX disc); in the manifest too, with `disc = dreamcast` and its product number
    std::vector<std::string> files;    // written, lower case
    std::uint64_t bytes = 0;           // the levels' files
    int sound_files = 0;               // the levels' own sound (plans THPS3+4.md L6): the WAVs and .sfx written (0: the levels play with THPS2's banks)
    std::string sound_error;           // why there is no sound when the disc has its banks
    int gaps = 0;                      // the gaps.bin rows that are gaps, not headers (plans THPS3+4.md L8; 0: none read)
    std::string gaps_error;            // why there are none
    int goal_levels = 0;               // the goals.bin levels (plans THPS3goals.md G2), or THPS4's goals4.bin levels (THPS4career.md F2); 0: none read
    std::string goals_error;           // why there are none
    opentony::runtime::imported::States assets;   // the other kinds, as the import has them now (with those it kept from the one before)
};

// The levels' gap rows (runtime/level_set.hpp GapRow): THPS3's table in its exe (loaded at 0x80010000 from file +0x800; the USA one's at
// 0x800bd108, found by its shape; name pointers addresses), up to the end row kind 0 id 0xffff); THPS4's per-level blocks in a CD.WAD overlay (HED hash kThps4GapOverlay, name pointers
// offsets into it; every 12-byte record found, empty slots and the strings between blocks skipped). Empty with `why` when the bytes hold no table.
constexpr std::uint32_t kThps4GapOverlay = 0x9eb19417;   // (its goal tables too: runtime/thps4_goals.hpp)
std::vector<opentony::runtime::level_set::GapRow> ps1_exe_gaps(const std::vector<std::uint8_t>& exe, std::string& why);
std::vector<opentony::runtime::level_set::GapRow> ps1_overlay_gaps(const std::vector<std::uint8_t>& overlay, std::string& why);

// THPS3's career goals (runtime/level_set.hpp GoalLevel): the exe's level table (USA SLUS_014.19: 0x800b9404, 0x174 bytes a row), found by the row
// whose world name pointer (+0x14) names "aafoun_T"; the rows from there while +0x14 names an "aa..._T" world. Empty with `why` when there is none.
std::vector<opentony::runtime::level_set::GoalLevel> ps1_exe_goals(const std::vector<std::uint8_t>& exe, std::string& why);

// Reads the image (.chd, .bin/.cue, .iso, or a .zip of one, unpacked beside the levels only as far as it is read and then removed), and writes every level's one-player files (runtime/level_set.hpp imported_files) to
// `imported_root`/<THPS3|THPS4>/ under their own lower-case names, through a folder beside it that replaces the old one only when all are written,
// with manifest.ini ([disc] boot, image, game; [files] name = size sha256; [sound] name = size). The levels' sound banks become WAVs under sound/ and
// their .sfx tables beside the level files (ps1_sound.hpp). `progress` gets (bytes done, bytes in all; 0, 0 while a zip is
// unpacked) and may stop it. `kinds` (bit(Kind)): the assets to read besides (core/ps1_assets.hpp); those left out stay as the import before had them.
bool import_ps1_levels(const std::filesystem::path& image, const std::filesystem::path& imported_root, LevelImport& result,
                       const std::function<bool(std::uint64_t, std::uint64_t)>& progress, std::string& error,
                       unsigned kinds = opentony::runtime::imported::kAllKinds);

// The free room import_ps1_levels needs at its fullest, of an image ps1_image_level_set knows (`set` its answer): the set beside the one it replaces, and for a zip the
// image unpacked. 0 when the image cannot be read (the import says why)
std::uint64_t ps1_import_room(const std::filesystem::path& image, int set, unsigned kinds = opentony::runtime::imported::kAllKinds);
// What the image's movies and songs take once imported; 0 when it has none that can be read. `about`: of a zip, by the game its name says (it is not unpacked for this)
std::uint64_t ps1_media_bytes(const std::filesystem::path& image, int set, bool& about);

// The set's import is whole (`imported_root`/<THPS1|THPS3|THPS4>/manifest.ini, written last), and the image it came from ("" if none)
bool ps1_levels_imported(const std::filesystem::path& imported_root, int set, std::string* image = nullptr);
// Every level's files are there and as long as the import wrote them (manifest.ini's [files]); THPS1's set has no level files. The game refuses a set that is not
// (standalone_level_set.cpp imported_files_present), and plays THPS2's level of the same row
bool ps1_levels_whole(const std::filesystem::path& imported_root, int set);
// The import has the levels' own sound (every bank's .sfx; an import made before L6 has none)
bool ps1_levels_sound(const std::filesystem::path& imported_root, int set);
// The import has the gaps (gaps.bin; an import made before L8 has none)
bool ps1_levels_gaps(const std::filesystem::path& imported_root, int set);
// The import has the goals and the contests' judges: THPS3's goals.bin "OTG2" (an import made before THPS3goals G2 has none, one before ClassicCareer C3 is
// "OTGL"), THPS4's goals4.bin of today's version and its item models (an import made before THPS4career F2 has neither)
bool ps1_levels_goals(const std::filesystem::path& imported_root, int set);
// The import has the models of the levels' stat points and decks (THPS3's sk3items.psx; an import made before FixBatchDec22 B3 has none). THPS4's come with its goals
bool ps1_levels_items(const std::filesystem::path& imported_root, int set);
// What an import cut off by a crash or a power cut left in the folder: the old import back in its place when the new one never got there, the half-made one and the
// unpacked image deleted (an hour old: a second launcher may be importing now)
void tidy_imports(const std::filesystem::path& imported_root);
// Deletes the set's folder (the launcher's Settings > Remove)
bool remove_ps1_levels(const std::filesystem::path& imported_root, int set, std::string& error);
}  // namespace thpsource2
