// THPSource2 launcher: THPS1's Dreamcast disc (a GD-ROM) in any form a player may have it in, as a DiscImage whose sectors are the disc's own (plans
// dreamcastTHPS1.md D1): a .gdi or .cue with its tracks, a .chd, one of the tracks alone, an .iso, a .cdi, a folder of these or of the disc's own files, or a .zip of any
// of them. The files are in the high-density area: a volume at sector 45000 whose files are spread over two data tracks, the second at another place on each
// region's disc. Sheets, headers and lists are untrusted: every size and offset is checked.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "iso9660.hpp"

namespace thpsource2 {

struct DreamcastDisc {
    std::unique_ptr<DiscImage> image;
    std::string product;    // "T40205N", from the disc's first sector ("" when that is missing: the disc's files in a folder)
    std::string region;     // "America", "Europe"
    std::vector<std::string> missing;   // the files that are not (whole) in the image: a home-made copy cut down to fit a CD
};

// -1: not a Dreamcast disc. 0: one that cannot be used, `error` says why (another game; a track that is not beside its sheet). 1: THPS1, in `disc`.
// THPS1 is known by HAWK.PSX of version 6 and B1HAWK01.BMP. `path` may be a folder (the best form in it or one level down); not a .zip
int open_dreamcast(const std::filesystem::path& path, DreamcastDisc& disc, std::string& error);

// What a Dreamcast disc in a zip needs unpacked; empty() when there is none the zip's list and the heads of its tracks show (a zipped .chd is only known once unpacked)
struct DreamcastZip {
    struct Item {
        std::string entry;   // in the zip
        std::string name;    // in the folder it is unpacked to
    };
    std::vector<Item> items;   // the first holds the volume
    std::string open;          // the file to open afterwards, "" for the folder
    std::string sheet;         // the text of `open` when it is to be written, not unpacked
    std::uint64_t bytes = 0;
    std::string error;         // a disc that cannot be put together
    bool empty() const { return items.empty() && error.empty(); }
};
DreamcastZip dreamcast_in_zip(const std::filesystem::path& zip);
// Unpacks it into `folder` and opens it there; false with `error` ("stopped" when `progress` answered false). The caller removes the folder
bool open_dreamcast_zip(const std::filesystem::path& zip, const DreamcastZip& plan, const std::filesystem::path& folder, DreamcastDisc& disc,
                        const std::function<bool()>& progress, std::string& error);

// The two files are tracks of one disc by their names ("track03.bin", "track05.bin"; "Game (Track 3).bin", "Game (Track 5).bin")
bool same_track_set(const std::filesystem::path& a, const std::filesystem::path& b);

}  // namespace thpsource2
