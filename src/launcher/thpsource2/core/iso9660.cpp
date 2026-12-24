#include "iso9660.hpp"

#include "chd.hpp"
#include "ini.hpp"

#include <algorithm>
#include <cstring>
#include <system_error>

namespace thpsource2 {

namespace {

constexpr std::uint32_t kSector = 2048;

std::uint32_t le32(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<std::uint32_t>(p[3]) << 24));
}

// Joliet names are UCS-2, big-endian; the game's files are ASCII, anything else becomes UTF-8
std::string ucs2_to_utf8(const std::uint8_t* p, std::size_t bytes) {
    std::string out;
    for (std::size_t k = 0; k + 1 < bytes; k += 2) {
        const unsigned c = (p[k] << 8) | p[k + 1];
        if (c < 0x80) {
            out.push_back(static_cast<char>(c));
        } else if (c < 0x800) {
            out.push_back(static_cast<char>(0xc0 | (c >> 6)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3f)));
        } else {
            out.push_back(static_cast<char>(0xe0 | (c >> 12)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3f)));
        }
    }
    return out;
}

DiscImage::Entry entry_of(const std::uint8_t* record, bool joliet) {
    DiscImage::Entry e;
    e.extent = le32(record + 2);
    e.size = le32(record + 10);
    e.directory = (record[25] & 0x02) != 0;
    const std::uint8_t length = record[32];
    e.name = joliet ? ucs2_to_utf8(record + 33, length) : std::string(reinterpret_cast<const char*>(record + 33), length);
    if (const auto semicolon = e.name.find(';'); semicolon != std::string::npos) {
        e.name.resize(semicolon);
    }
    if (!e.name.empty() && e.name.back() == '.') {
        e.name.pop_back();
    }
    return e;
}

}  // namespace

DiscImage::DiscImage() = default;
DiscImage::~DiscImage() = default;

std::uint64_t DiscImage::end_of(const Entry& file) const {
    return (static_cast<std::uint64_t>(file.extent) + (static_cast<std::uint64_t>(file.size) + kSector - 1) / kSector) * sector_size_ + data_offset_;
}

std::unique_ptr<DiscImage> DiscImage::open(const std::filesystem::path& path, std::string& error) {
    auto image = std::unique_ptr<DiscImage>(new DiscImage());
    if (ChdFile::is_chd(path)) {
        // a CD CHD: 2448-byte frames (2352 + subcode); the data is at 0 (cooked Mode 1), 16 (raw Mode 1) or 24 (raw Mode 2, the PSX's)
        image->chd_ = ChdFile::open(path, error);
        if (!image->chd_) {
            return nullptr;
        }
        image->sector_size_ = image->chd_->unit_bytes();
        bool found = false;
        for (const std::uint32_t offset : {24u, 16u, 0u}) {
            image->data_offset_ = offset;
            std::uint8_t sector[kSector];
            if (image->read_sector(16, sector) && sector[0] >= 1 && std::memcmp(sector + 1, "CD001", 5) == 0) {
                found = true;
                image->raw_ = offset == 24;
                break;
            }
        }
        if (!found) {
            error = image->chd_->error().empty() ? path.filename().string() + " is a CHD with no ISO 9660 data track (not a CD of a game's files)"
                                                 : path.filename().string() + ": " + image->chd_->error();
            return nullptr;
        }
        return open_volume(std::move(image), path, error);
    }
    image->file_.open(path, std::ios::binary);
    if (!image->file_) {
        error = "cannot open " + path.string();
        return nullptr;
    }
    // the first volume descriptor is sector 16; its "CD001" says how the sectors are laid out: 2048-byte sectors (.iso), raw 2352-byte ones in Mode 1
    // (data at 16) or Mode 2 (at 24, .bin/.img/.mdf), 2336-byte Mode 2 ones, or 2448 bytes with the subchannel; an image may also start late (a
    // pregap, or a container's header: .nrg, some .mdf), so the first megabytes are searched for the descriptor when no layout fits at once
    struct Layout {
        std::uint32_t size, offset;
    };
    static constexpr Layout kLayouts[] = {{2048, 0}, {2352, 16}, {2352, 24}, {2336, 8}, {2448, 16}, {2448, 24}};
    auto descriptor_at = [&](std::uint64_t at) {
        std::uint8_t header[8] = {};
        image->file_.clear();
        image->file_.seekg(static_cast<std::streamoff>(at));
        image->file_.read(reinterpret_cast<char*>(header), sizeof header);
        return image->file_ && header[0] >= 1 && std::memcmp(header + 1, "CD001", 5) == 0;
    };
    bool found = false;
    for (const Layout& layout : kLayouts) {
        if (descriptor_at(16ull * layout.size + layout.offset)) {
            image->sector_size_ = layout.size;
            image->data_offset_ = layout.offset;
            image->raw_ = layout.offset == 24 || layout.size == 2336;
            found = true;
            break;
        }
    }
    if (!found) {
        constexpr std::size_t kSearch = 8u << 20;
        std::vector<std::uint8_t> head(kSearch);
        image->file_.clear();
        image->file_.seekg(0);
        image->file_.read(reinterpret_cast<char*>(head.data()), static_cast<std::streamsize>(head.size()));
        head.resize(static_cast<std::size_t>(std::max<std::streamsize>(image->file_.gcount(), 0)));
        for (std::size_t at = 0; !found && at + 6 <= head.size(); ++at) {
            if (head[at] != 1 || std::memcmp(head.data() + at + 1, "CD001", 5) != 0) {
                continue;
            }
            for (const Layout& layout : kLayouts) {
                const std::uint64_t first = 16ull * layout.size + layout.offset;
                if (at >= first && descriptor_at(at + layout.size)) {   // the next sector is a descriptor too (a terminator at least)
                    image->sector_size_ = layout.size;
                    image->data_offset_ = static_cast<std::uint32_t>(at - first) + layout.offset;
                    image->raw_ = layout.offset == 24 || layout.size == 2336;
                    found = true;
                    break;
                }
            }
        }
    }
    if (!found) {
        error = path.filename().string() + " is not an ISO 9660 disc image (no CD001 volume descriptor)";
        return nullptr;
    }
    return open_volume(std::move(image), path, error);
}

std::unique_ptr<DiscImage> DiscImage::open_volume(std::unique_ptr<DiscImage> image, const std::filesystem::path& path, std::string& error) {
    std::uint8_t sector[kSector];
    bool have_primary = false;
    for (std::uint32_t lba = 16; lba < 64; ++lba) {
        if (!image->read_sector(lba, sector) || std::memcmp(sector + 1, "CD001", 5) != 0) {
            break;
        }
        const std::uint8_t type = sector[0];
        if (type == 255) {
            break;
        }
        const bool joliet = type == 2 && sector[88] == '%' && sector[89] == '/' && (sector[90] == '@' || sector[90] == 'C' || sector[90] == 'E');
        if ((type == 1 && !have_primary) || joliet) {
            image->root_ = entry_of(sector + 156, false);
            image->root_.name.clear();
            image->joliet_ = joliet;
            have_primary = true;
        }
    }
    if (!have_primary) {
        error = path.filename().string() + " has no primary volume descriptor";
        return nullptr;
    }
    return image;
}

std::unique_ptr<DiscImage> DiscImage::open_tracks(std::vector<std::filesystem::path> files, std::unique_ptr<ChdFile> chd, std::vector<Track> tracks, std::string& error) {
    if (tracks.empty()) {
        error = "it has no data track";
        return nullptr;
    }
    auto image = std::unique_ptr<DiscImage>(new DiscImage());
    image->files_ = std::move(files);
    image->chd_ = std::move(chd);
    image->tracks_ = {tracks.front()};
    std::uint8_t sector[kSector];
    const std::uint32_t first = tracks.front().lba;
    if (!image->read_sector(first + 16, sector) || sector[0] != 1 || std::memcmp(sector + 1, "CD001", 5) != 0) {
        error = "no volume descriptor (CD001) in its data track" + image->read_error();
        return nullptr;
    }
    const Entry root = entry_of(sector + 156, false);
    const auto is_root = [&](std::uint32_t lba) {   // a folder's first record is itself
        return image->read_sector(lba, sector) && sector[0] >= 34 && le32(sector + 2) == root.extent && (sector[25] & 0x02) != 0 && sector[32] == 1 && sector[33] == 0;
    };
    if (!is_root(root.extent)) {
        constexpr std::uint32_t kSearch = 4096;
        std::uint32_t at = 17;
        while (at < kSearch && !is_root(first + at)) {
            ++at;
        }
        if (at == kSearch || root.extent < at) {
            error = "its list of files is not where the disc says";
            return nullptr;
        }
        tracks.front().lba = root.extent - at;
    }
    std::sort(tracks.begin(), tracks.end(), [](const Track& a, const Track& b) { return a.lba < b.lba; });
    image->tracks_ = std::move(tracks);
    image->root_ = root;
    image->root_.name.clear();
    return image;
}

std::unique_ptr<DiscImage> DiscImage::open_folder(const std::filesystem::path& folder, std::string& error) {
    auto image = std::unique_ptr<DiscImage>(new DiscImage());
    image->folder_ = true;
    image->root_.directory = true;
    std::error_code ec;
    std::uint64_t lba = 16;
    for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code skip;
        const std::uint64_t size = it->is_regular_file(skip) ? it->file_size(skip) : 0;
        if (skip || !it->is_regular_file(skip)) {
            continue;
        }
        const std::uint64_t sectors = (size + kSector - 1) / kSector;
        if (size > 0xffffffffu || lba + sectors > (1u << 20) || image->files_.size() >= 4096) {   // (2 GB: no disc's)
            error = folder.string() + " holds more than a disc does";
            return nullptr;
        }
        Entry e;
        e.name = it->path().filename().string();
        e.extent = static_cast<std::uint32_t>(lba);
        e.size = static_cast<std::uint32_t>(size);
        if (sectors != 0) {   // (a disc has empty files too)
            image->tracks_.push_back({image->files_.size(), 0, kSector, e.extent, static_cast<std::uint32_t>(sectors)});
        }
        image->files_.push_back(it->path());
        image->folder_files_.push_back(std::move(e));
        lba += sectors;
    }
    if (image->files_.empty()) {
        error = folder.string() + " has no files";
        return nullptr;
    }
    return image;
}

const DiscImage::Track* DiscImage::track_of(std::uint32_t lba) const {
    auto after = std::upper_bound(tracks_.begin(), tracks_.end(), lba, [](std::uint32_t v, const Track& t) { return v < t.lba; });
    if (after == tracks_.begin() || lba - (after - 1)->lba >= (after - 1)->sectors) {
        return nullptr;
    }
    return &*(after - 1);
}

bool DiscImage::holds(const Entry& file) const {
    for (std::uint64_t lba = file.extent, end = lba + (static_cast<std::uint64_t>(file.size) + kSector - 1) / kSector; !tracks_.empty() && lba < end;) {
        const Track* track = lba > 0xffffffffu ? nullptr : track_of(static_cast<std::uint32_t>(lba));
        if (track == nullptr) {
            return false;
        }
        lba = static_cast<std::uint64_t>(track->lba) + track->sectors;
    }
    return true;
}

bool DiscImage::read_sector(std::uint32_t lba, std::uint8_t* out) {
    if (!tracks_.empty()) {
        const Track* track = track_of(lba);
        if (track == nullptr) {
            return false;
        }
        const std::uint64_t at = track->offset + static_cast<std::uint64_t>(lba - track->lba) * track->stride;
        if (chd_) {
            return at + kSector <= chd_->logical_bytes() && chd_->read(at, out, kSector);
        }
        if (open_file_ != track->file) {
            file_.close();
            file_.clear();
            file_.open(files_[track->file], std::ios::binary);
            open_file_ = track->file;
        }
        if (!file_ || static_cast<std::uint64_t>(file_.tellg()) != at) {
            file_.clear();
            file_.seekg(static_cast<std::streamoff>(at));
        }
        file_.read(reinterpret_cast<char*>(out), kSector);
        const auto got = static_cast<std::size_t>(std::max<std::streamsize>(file_.gcount(), 0));
        if (folder_ && got > 0 && got < kSector) {   // a file's last sector
            std::memset(out + got, 0, kSector - got);
            return true;
        }
        return got == kSector;
    }
    if (chd_) {
        const std::uint64_t at = static_cast<std::uint64_t>(lba) * sector_size_ + data_offset_;
        return at + kSector <= chd_->logical_bytes() && chd_->read(at, out, kSector);
    }
    file_.clear();
    file_.seekg(static_cast<std::streamoff>(lba) * sector_size_ + data_offset_);
    file_.read(reinterpret_cast<char*>(out), kSector);
    return static_cast<bool>(file_);
}

bool DiscImage::read_raw(std::uint32_t lba, std::uint8_t* out) {
    constexpr std::uint32_t kRaw = 2336;
    if (!raw_) {
        return false;
    }
    const std::uint64_t at = static_cast<std::uint64_t>(lba) * sector_size_ + data_offset_ - 8;
    if (chd_) {
        return at + kRaw <= chd_->logical_bytes() && chd_->read(at, out, kRaw);
    }
    if (file_.fail() || static_cast<std::uint64_t>(file_.tellg()) != at) {   // (sectors in a row are read without a seek, which would drop the stream's buffer)
        file_.clear();
        file_.seekg(static_cast<std::streamoff>(at));
    }
    file_.read(reinterpret_cast<char*>(out), kRaw);
    return static_cast<bool>(file_);
}

std::string DiscImage::read_error() const { return chd_ && !chd_->error().empty() ? ": " + chd_->error() : std::string(); }

std::vector<DiscImage::Entry> DiscImage::list(const Entry& directory) {
    if (folder_) {
        return directory.extent == root_.extent ? folder_files_ : std::vector<Entry>{};
    }
    std::vector<Entry> entries;
    std::uint8_t sector[kSector];
    const std::uint32_t sectors = std::min<std::uint32_t>(directory.size, 16u << 20) / kSector + (directory.size % kSector != 0 ? 1 : 0);   // (a damaged size is no reason to read on for ever)
    for (std::uint32_t s = 0; s < sectors; ++s) {
        if (!read_sector(directory.extent + s, sector)) {
            break;
        }
        std::uint32_t at = 0;
        while (at < kSector) {
            const std::uint8_t length = sector[at];
            if (length == 0 || at + length > kSector || length < 34 || 33u + sector[at + 32] > length) {
                break;   // the records of a sector never cross into the next; a zero length ends this one
            }
            const std::uint8_t name_length = sector[at + 32];
            const bool self_or_parent = name_length == 1 && (sector[at + 33] == 0 || sector[at + 33] == 1);
            if (!self_or_parent) {
                entries.push_back(entry_of(sector + at, joliet_));
            }
            at += length;
        }
    }
    return entries;
}

std::optional<DiscImage::Entry> DiscImage::find(std::string_view path) {
    Entry current = root_;
    std::size_t start = 0;
    while (start < path.size()) {
        std::size_t end = path.find_first_of("/\\", start);
        if (end == std::string_view::npos) {
            end = path.size();
        }
        const std::string_view part = path.substr(start, end - start);
        start = end + 1;
        if (part.empty()) {
            continue;
        }
        if (!current.directory) {
            return std::nullopt;
        }
        bool found = false;
        for (const Entry& entry : list(current)) {
            if (equal_nocase(entry.name, part)) {
                current = entry;
                found = true;
                break;
            }
        }
        if (!found) {
            return std::nullopt;
        }
    }
    return current;
}

bool DiscImage::read(const Entry& file, std::vector<std::uint8_t>& out, std::uint64_t limit) {
    out.clear();
    if (file.directory || file.size > limit) {
        return false;
    }
    out.resize(file.size);
    std::uint8_t sector[kSector];
    std::uint32_t lba = file.extent;
    for (std::uint64_t at = 0; at < file.size; at += kSector) {
        if (!read_sector(lba++, sector)) {
            out.clear();
            return false;
        }
        std::memcpy(out.data() + at, sector, std::min<std::uint64_t>(kSector, file.size - at));
    }
    return true;
}

bool DiscImage::extract(const Entry& file, const std::filesystem::path& to, const std::function<bool(std::uint64_t)>& progress) {
    std::error_code ec;
    std::filesystem::create_directories(to.parent_path(), ec);
    std::filesystem::path partial = to;
    partial += ".part";
    std::ofstream out(partial, std::ios::binary | std::ios::trunc);
    if (!out) {
        return false;
    }
    std::uint8_t sector[kSector];
    std::uint64_t left = file.size;
    std::uint32_t lba = file.extent;
    while (left > 0) {
        if (!read_sector(lba++, sector)) {
            out.close();
            std::filesystem::remove(partial, ec);
            return false;
        }
        const std::uint32_t chunk = left < kSector ? static_cast<std::uint32_t>(left) : kSector;
        out.write(reinterpret_cast<const char*>(sector), chunk);
        left -= chunk;
        if (progress && !progress(chunk)) {
            out.close();
            std::filesystem::remove(partial, ec);
            return false;
        }
    }
    out.close();
    if (!out) {
        std::filesystem::remove(partial, ec);
        return false;
    }
    std::filesystem::rename(partial, to, ec);
    return !ec;
}

}  // namespace thpsource2
