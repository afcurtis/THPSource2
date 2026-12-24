// THPSource2 launcher: read-only ISO 9660 (with Joliet names when present) for importing the game's files from a disc image. Sectors may be the plain
// 2048-byte kind (.iso) or raw 2352-byte ones (.bin/.img, Mode 1 or Mode 2 Form 1, as the disc image tony works from: game/THPS2.img), or a CD CHD's
// frames (core/chd.hpp: a PSX disc of THPS3 / THPS4).
#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace thpsource2 {

class ChdFile;

class DiscImage {
public:
    struct Entry {
        std::string name;   // without the ";1" version
        bool directory = false;
        std::uint32_t extent = 0;   // first sector
        std::uint32_t size = 0;     // bytes
    };

    DiscImage();
    ~DiscImage();
    static std::unique_ptr<DiscImage> open(const std::filesystem::path& path, std::string& error);

    // A disc in pieces (a GD-ROM: core/dreamcast_disc.cpp): data tracks, each a run of sectors in one of `files` or in the CHD, at its place on the disc
    struct Track {
        std::size_t file = 0;         // in `files`; unused with a CHD
        std::uint64_t offset = 0;     // of the first sector's 2048 bytes
        std::uint32_t stride = 2048;  // from a sector to the next
        std::uint32_t lba = 0, sectors = 0;
    };
    // The volume is in the first track, at its sector 16. The files' addresses may count from elsewhere than the track's place says (an .iso, a home-made copy):
    // the root folder, which names its own address, tells, and the track is moved there. nullptr with `error` when there is no volume
    static std::unique_ptr<DiscImage> open_tracks(std::vector<std::filesystem::path> files, std::unique_ptr<ChdFile> chd, std::vector<Track> tracks, std::string& error);
    // The files of a folder as a disc's root (no subfolders)
    static std::unique_ptr<DiscImage> open_folder(const std::filesystem::path& folder, std::string& error);
    // every sector of the file is there
    bool holds(const Entry& file) const;
    bool read_sector(std::uint32_t lba, std::uint8_t* out);   // 2048 bytes
    const std::vector<Track>& tracks() const { return tracks_; }

    const Entry& root() const { return root_; }
    std::vector<Entry> list(const Entry& directory);
    // the image file's bytes up to the end of `file` (not of a CHD): how much of an image must be there to read it
    std::uint64_t end_of(const Entry& file) const;
    // "SETUP/data/ALL.PKR", any case; nullopt when a part of the path is missing
    std::optional<Entry> find(std::string_view path);
    // false when the image cannot be read or `keep_going` answers false (the partial file is removed)
    bool extract(const Entry& file, const std::filesystem::path& to, const std::function<bool(std::uint64_t)>& progress);
    // A CD sector's 2336 bytes after its header: the subheader, twice (file, channel, submode, coding), then 2328 of data, sound or both (XA sound and the
    // PSX's films are read so). has_raw: the image keeps them (not an .iso, nor a Mode 1 disc)
    bool has_raw() const { return raw_; }
    bool read_raw(std::uint32_t lba, std::uint8_t* out);
    std::string read_error() const;   // why the last read failed, as ": reason", when the image says ("" for one cut short)
    // a small file's bytes in memory (THawk2.exe, to tell which release the image is); false when it is over `limit` or cannot be read
    bool read(const Entry& file, std::vector<std::uint8_t>& out, std::uint64_t limit);

private:
    static std::unique_ptr<DiscImage> open_volume(std::unique_ptr<DiscImage> image, const std::filesystem::path& path, std::string& error);
    const Track* track_of(std::uint32_t lba) const;
    std::ifstream file_;
    std::unique_ptr<ChdFile> chd_;   // set: the sectors are the CHD's frames
    std::uint32_t sector_size_ = 2048;
    std::uint32_t data_offset_ = 0;
    bool joliet_ = false;
    bool raw_ = false;   // data_offset_ - 8 is a Mode 2 sector's subheader
    std::vector<Track> tracks_;   // by lba; empty: one image
    std::vector<std::filesystem::path> files_;
    std::size_t open_file_ = static_cast<std::size_t>(-1);   // the one file_ has open (a folder has more files than a program may)
    bool folder_ = false;
    std::vector<Entry> folder_files_;
    Entry root_;
};

}  // namespace thpsource2
