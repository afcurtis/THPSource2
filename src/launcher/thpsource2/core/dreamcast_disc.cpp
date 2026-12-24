#include "dreamcast_disc.hpp"

#include "chd.hpp"
#include "ini.hpp"
#include "zip_archive.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <optional>
#include <system_error>

namespace thpsource2 {

namespace fs = std::filesystem;

namespace {

constexpr std::uint32_t kHighDensity = 45000, kDiscEnd = 549150, kGap = 150;   // sectors: where a GD-ROM's files begin, where every GD-ROM ends, the gap after a track

std::uint32_t le32(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<std::uint32_t>(p[3]) << 24));
}
std::uint32_t le16(const std::uint8_t* p) { return static_cast<std::uint32_t>(p[0] | (p[1] << 8)); }

std::string lower(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}
std::string extension(const std::string& name) {
    const std::size_t dot = name.find_last_of("./\\");
    return dot == std::string::npos || name[dot] != '.' ? std::string() : lower(name.substr(dot));
}
std::string leaf(const std::string& name) { return name.substr(name.find_last_of("/\\") + 1); }   // (npos + 1 is 0)
bool track_extension(const std::string& name) {
    const std::string ext = extension(name);
    return ext == ".bin" || ext == ".raw" || ext == ".iso" || ext == ".img";
}

// The files beside each other that a disc is put together from: a folder's, or those in one folder of a zip
struct Files {
    struct File {
        std::string name;
        std::uint64_t size = 0;
    };
    std::vector<File> files;
    std::function<std::vector<std::uint8_t>(const std::string&, std::uint64_t at, std::size_t size)> read;   // shorter when it ends before

    const File* find(const std::string& name) const {
        const auto it = std::find_if(files.begin(), files.end(), [&](const File& f) { return equal_nocase(f.name, name); });
        return it == files.end() ? nullptr : &*it;
    }
    std::string text(const std::string& name) const {
        const std::vector<std::uint8_t> bytes = read(name, 0, 1u << 16);
        return {bytes.begin(), bytes.end()};
    }
};

Files files_of(const fs::path& folder) {
    Files out;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end && out.files.size() < 4096; it.increment(ec)) {
        std::error_code skip;
        if (it->is_regular_file(skip)) {
            out.files.push_back({it->path().filename().string(), it->file_size(skip)});
        }
    }
    std::sort(out.files.begin(), out.files.end(), [](const Files::File& a, const Files::File& b) { return a.name < b.name; });
    out.read = [folder](const std::string& name, std::uint64_t at, std::size_t size) {
        std::ifstream in(folder / name, std::ios::binary);
        in.seekg(static_cast<std::streamoff>(at));
        std::vector<std::uint8_t> bytes(size);
        in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
        bytes.resize(static_cast<std::size_t>(std::max<std::streamsize>(in.gcount(), 0)));
        return bytes;
    };
    return out;
}

std::string folder_in_zip(const std::string& name) { return name.substr(0, name.find_last_of('/') + 1); }

Files files_of(ZipArchive& zip, const std::string& folder) {
    Files out;
    for (const ZipArchive::Entry& e : zip.entries()) {
        if (!e.directory && folder_in_zip(e.name) == folder) {
            out.files.push_back({leaf(e.name), e.size});
        }
    }
    out.read = [&zip, folder](const std::string& name, std::uint64_t at, std::size_t size) {
        std::vector<std::uint8_t> bytes;
        const ZipArchive::Entry* e = zip.find(folder + name);
        if (e == nullptr || at > (4u << 20)) {   // (unpacked from its start: only the heads are asked for)
            return bytes;
        }
        std::string ignored;
        zip.stream(*e, [&](const std::uint8_t* data, std::size_t n) {
            bytes.insert(bytes.end(), data, data + n);
            return bytes.size() < at + size;
        }, e->size, ignored);
        bytes.erase(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(std::min<std::uint64_t>(at, bytes.size())));
        bytes.resize(std::min(bytes.size(), size));
        return bytes;
    };
    return out;
}

// A data track of a sheet or a set of files
struct Piece {
    std::string file;
    std::uint64_t offset = 0;          // of its first sector
    std::uint32_t size = 2352;         // a sector's
    std::uint32_t lba = 0, sectors = 0;
    bool sure = true;                  // of `lba`
};
struct Pieces {
    std::vector<Piece> data;   // by place
    std::string error;         // why there are none, though a sheet or the files' names promise them
};

bool synced(const std::vector<std::uint8_t>& sector) {
    static constexpr std::uint8_t kSync[12] = {0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0};
    return sector.size() >= 16 && std::memcmp(sector.data(), kSync, 12) == 0;
}
// A raw data sector's own address (minutes, seconds, frames in BCD, 150 sectors ahead)
std::optional<std::uint32_t> sector_address(const std::vector<std::uint8_t>& sector) {
    if (!synced(sector)) {
        return std::nullopt;
    }
    std::uint32_t v[3];
    for (int k = 0; k < 3; ++k) {
        const std::uint8_t b = sector[static_cast<std::size_t>(12 + k)];
        if ((b & 15) > 9 || b > 0xf9) {   // (a GD-ROM's end is at 122 minutes: the tens go on as hex digits)
            return std::nullopt;
        }
        v[k] = static_cast<std::uint32_t>(b >> 4) * 10 + (b & 15);
    }
    const std::uint32_t at = (v[0] * 60 + v[1]) * 75 + v[2];
    return v[1] < 60 && v[2] < 75 && at >= 150 ? std::optional<std::uint32_t>(at - 150) : std::nullopt;
}

DiscImage::Track track_of(const Piece& p, std::size_t file, const std::vector<std::uint8_t>& head) {
    const std::uint32_t in_sector = p.size == 2048 ? 0 : p.size == 2336 ? 8 : head.size() > 15 && head[15] == 2 ? 24 : 16;
    return {file, p.offset + in_sector, p.size, p.lba, p.sectors};
}

std::vector<std::string> lines_of(const std::string& text) {
    std::vector<std::string> lines;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t end = std::min(text.find_first_of("\r\n", at), text.size());
        const std::size_t first = text.find_first_not_of(" \t", at);
        if (first < end) {
            lines.push_back(text.substr(first, end - first));
        }
        at = end + 1;
    }
    return lines;
}

// "3 45000 4 2352 track03.bin 0", the name with or without quotes, spaces in it either way
Pieces read_gdi(const std::string& text, const Files& files, const std::string& sheet) {
    Pieces out;
    for (const std::string& line : lines_of(text)) {
        unsigned long v[4] = {};
        const char* at = line.c_str();
        int numbers = 0;
        while (numbers < 4) {
            char* end = nullptr;
            v[numbers] = std::strtoul(at, &end, 10);
            if (end == at) {
                break;
            }
            at = end;
            ++numbers;
        }
        std::string name = at;
        name.erase(0, name.find_first_not_of(" \t"));
        while (!name.empty() && (name.back() == ' ' || name.back() == '\t')) {
            name.pop_back();
        }
        const std::size_t last = name.find_last_of(" \t");
        if (numbers < 4 || last == std::string::npos) {
            continue;   // (the first line: the number of tracks)
        }
        const std::uint64_t offset = std::strtoull(name.c_str() + last, nullptr, 10);
        name = name.substr(0, name.find_last_not_of(" \t", last) + 1);
        if (name.size() >= 2 && name.front() == '"' && name.back() == '"') {
            name = name.substr(1, name.size() - 2);
        }
        name = leaf(name);
        if ((v[2] & 4) == 0 || v[1] < kHighDensity || v[1] >= kDiscEnd) {
            continue;   // sound, or the warning at the disc's start
        }
        const Files::File* file = files.find(name);
        if (file == nullptr) {
            out.error = sheet + " names " + name + ", which is not beside it";
            return out;
        }
        Piece p{file->name, offset, static_cast<std::uint32_t>(v[3]), static_cast<std::uint32_t>(v[1]), 0};
        if ((p.size != 2048 && p.size != 2352 && p.size != 2336) || offset >= file->size) {
            out.error = sheet + " is damaged (its line on " + name + ")";
            return out;
        }
        if (p.size != 2352 && offset == 0 && file->size % 2352 == 0 && synced(files.read(p.file, 0, 16))) {
            p.size = 2352;   // (a sheet written for the other kind of track)
        }
        p.sectors = static_cast<std::uint32_t>(std::min<std::uint64_t>((file->size - offset) / p.size, kDiscEnd));
        out.data.push_back(p);
    }
    return out;
}

// The Redump way: a FILE a track, the gaps in the files, so a track's place is the sum of those before it in its area
Pieces read_cue(const std::string& text, const Files& files, const std::string& sheet) {
    Pieces out;
    std::uint64_t file_lba = 0, next_lba = 0;   // the FILE's place, and the one after it
    std::string name;
    const Files::File* file = nullptr;
    bool high = false, sure = true, data = false;
    int number = 0;
    std::uint32_t size = 0;
    struct Found {
        Piece piece;
        bool high;
    };
    std::vector<Found> found;
    std::string missing;
    const auto begin_high = [&] {
        if (!high) {
            high = sure = true;
            next_lba = kHighDensity;
        }
    };
    bool in_new_file = false;
    for (const std::string& line : lines_of(text)) {
        const std::string low = lower(line);
        if (low.rfind("rem", 0) == 0) {
            if (low.find("high-density") != std::string::npos) {
                begin_high();
            }
        } else if (low.rfind("file ", 0) == 0) {
            const std::size_t open = line.find('"'), close = line.rfind('"');
            name = open != std::string::npos && close > open ? line.substr(open + 1, close - open - 1) : line.substr(5, std::max<std::size_t>(line.find_last_of(' '), 5) - 5);
            name = leaf(name);
            file = files.find(name);
            in_new_file = true;
        } else if (low.rfind("track ", 0) == 0) {
            number = std::atoi(low.c_str() + 6);
            if (number == 3) {
                begin_high();   // (a sheet that says nothing of the areas; a GD-ROM's third track is the first of the second)
            }
            data = low.find("mode1") != std::string::npos || low.find("mode2") != std::string::npos;
            const std::size_t slash = low.find('/');
            size = data && slash != std::string::npos ? static_cast<std::uint32_t>(std::strtoul(low.c_str() + slash + 1, nullptr, 10)) : 2352;
            if (size != 2048 && size != 2336 && size != 2352) {
                out.error = sheet + " is damaged (its track " + std::to_string(number) + ")";
                return out;
            }
            if (in_new_file) {
                file_lba = next_lba;
                next_lba += file != nullptr ? file->size / size : 0;
                sure = sure && file != nullptr;
                in_new_file = false;
                if (file == nullptr && data && missing.empty() && high) {
                    missing = sheet + " names " + name + ", which is not beside it";
                }
            }
        } else if (low.rfind("index 01", 0) == 0 && data && file != nullptr) {
            unsigned v[3] = {};
            const char* at = low.c_str() + 8;
            for (unsigned& part : v) {
                char* end = nullptr;
                part = static_cast<unsigned>(std::min(std::strtoul(at, &end, 10), 1000ul));
                at = *end == ':' ? end + 1 : end;
            }
            const std::uint64_t index = (v[0] * 60ull + v[1]) * 75 + v[2];
            Piece p{file->name, index * size, size, 0, 0, sure};
            if (p.offset >= file->size) {
                out.error = sheet + " is damaged (its track " + std::to_string(number) + ")";
                return out;
            }
            p.sectors = static_cast<std::uint32_t>(std::min<std::uint64_t>((file->size - p.offset) / size, kDiscEnd));
            p.lba = static_cast<std::uint32_t>(std::min<std::uint64_t>(file_lba + index, kDiscEnd));
            if (const auto address = size == 2352 && high ? sector_address(files.read(p.file, p.offset, 16)) : std::nullopt; address && *address >= kHighDensity) {
                p.lba = *address;
                p.sure = true;
            }
            found.push_back({p, high});
        }
    }
    const bool any_high = std::any_of(found.begin(), found.end(), [](const Found& f) { return f.high; });
    if (!missing.empty()) {
        out.error = missing;
        return out;
    }
    for (const Found& f : found) {
        if (f.high || !any_high) {   // (no second area: a home-made copy on a CD)
            out.data.push_back(f.piece);
        }
    }
    if (out.data.size() > 1 && !out.data.back().sure && out.data.back().sectors < kDiscEnd - kHighDensity) {
        out.data.back().lba = kDiscEnd - out.data.back().sectors;   // a sound track is missing: a GD-ROM's last track ends where the disc does
    }
    return out;
}

// "Game (Track 3).bin" -> {"game (", ").bin"...}: the name with its number taken out, and the number; 0 when it is no track's name
int track_number(const std::string& file, std::string& rest) {
    const std::string name = lower(leaf(file));
    const std::size_t word = name.rfind("track");
    if (word == std::string::npos || !track_extension(name)) {
        return 0;
    }
    std::size_t at = word + 5;
    while (at < name.size() && (name[at] == ' ' || name[at] == '_' || name[at] == '-')) {
        ++at;
    }
    std::size_t end = at;
    while (end < name.size() && std::isdigit(static_cast<unsigned char>(name[end]))) {
        ++end;
    }
    if (end == at || end - at > 2) {
        return 0;
    }
    rest = name.substr(0, at) + "#" + name.substr(end, name.find_last_of('.') - end);
    return std::atoi(name.substr(at, end - at).c_str());
}

// The tracks by their names, with no sheet: `file` is any of them
Pieces read_loose(const std::string& file, const Files& files) {
    Pieces out;
    std::string set, rest;
    if (track_number(file, set) == 0) {
        return out;
    }
    std::map<int, const Files::File*> tracks;
    for (const Files::File& f : files.files) {
        if (const int n = track_number(f.name, rest); n > 0 && rest == set && f.size != 0) {
            tracks.emplace(n, &f);
        }
    }
    if (tracks.lower_bound(3) == tracks.end()) {   // the warning alone: does the disc say it is a Dreamcast's?
        const std::vector<std::uint8_t> head = files.read(file, 0, 64);
        const std::string text(head.begin(), head.end());
        if (text.find("SEGA SEGAKATANA") != std::string::npos) {
            out.error = "the disc's files are in track 3 and those after it, which are not beside " + leaf(file);
        }
        return out;
    }
    std::uint64_t lba = kHighDensity;
    bool sure = true;
    int before = 2;
    for (auto it = tracks.lower_bound(3); it != tracks.end(); ++it) {
        const Files::File& f = *it->second;
        sure = sure && it->first == before + 1;
        before = it->first;
        const std::vector<std::uint8_t> head = files.read(f.name, 0, 16);
        Piece p{f.name, 0, 2352, static_cast<std::uint32_t>(std::min<std::uint64_t>(lba, kDiscEnd)), 0, sure};
        bool data = synced(head);
        if (const auto address = sector_address(head); address && *address >= kHighDensity) {
            p.lba = *address;
            lba = p.lba;
            p.sure = sure = true;
        } else if (!data && f.size % 2048 == 0 && (f.size % 2352 != 0 || extension(f.name) == ".iso")) {
            p.size = 2048;
            data = true;
            if (out.data.empty()) {
                p.sure = true;
            } else if (std::next(it) == tracks.end() && f.size / 2048 < kDiscEnd - kHighDensity) {
                p.lba = static_cast<std::uint32_t>(kDiscEnd - f.size / 2048);   // the gaps may be in the sound track's file or left out: the disc's end is sure
                p.sure = true;
            }
        }
        p.sectors = static_cast<std::uint32_t>(std::min<std::uint64_t>(f.size / p.size, kDiscEnd));
        if (data) {
            out.data.push_back(p);
        }
        lba += p.sectors + kGap;
    }
    if (tracks.count(3) == 0 && !out.data.empty()) {
        out.data.clear();
        out.error = "the disc's track 3 is not beside " + leaf(file);
    }
    return out;
}

// DiscJuggler's .cdi: the sessions' and tracks' list at the file's end, the tracks from its start. Written from the format alone (no copy seen)
Pieces read_cdi(const Files& files, const std::string& name) {
    Pieces out;
    const Files::File* file = files.find(name);
    if (file == nullptr || file->size < 8) {
        return out;
    }
    const std::vector<std::uint8_t> end = files.read(name, file->size - 8, 8);
    const std::uint32_t version = end.size() == 8 ? le32(end.data()) : 0, place = end.size() == 8 ? le32(end.data() + 4) : 0;
    constexpr std::uint32_t kV2 = 0x80000004u, kV3 = 0x80000005u, kV35 = 0x80000006u;
    if ((version != kV2 && version != kV3 && version != kV35) || place == 0 || place >= file->size) {
        return out;
    }
    const std::string damaged = "its list of tracks is damaged";
    const std::vector<std::uint8_t> h = files.read(name, version == kV35 ? file->size - place : place, 1u << 20);
    std::size_t at = 0;
    bool ok = true;
    const auto skip = [&](std::size_t n) {
        ok = ok && n <= h.size() - at;
        at = ok ? at + n : at;
    };
    const auto u32 = [&] {
        const std::size_t from = at;
        skip(4);
        return ok ? le32(h.data() + from) : 0u;
    };
    const auto u16 = [&] {
        const std::size_t from = at;
        skip(2);
        return ok ? le16(h.data() + from) : 0u;
    };
    std::uint64_t position = 0;
    const std::uint32_t sessions = u16();
    for (std::uint32_t s = 0; ok && s < sessions && s < 100; ++s) {
        const std::uint32_t tracks = u16();
        for (std::uint32_t t = 0; ok && t < tracks && t < 100; ++t) {
            if (u32() != 0) {
                skip(8);
            }
            static constexpr std::uint8_t kMark[10] = {0, 0, 1, 0, 0, 0, 255, 255, 255, 255};
            for (int k = 0; k < 2; ++k) {
                const std::size_t from = at;
                skip(10);
                ok = ok && std::memcmp(h.data() + from, kMark, 10) == 0;
            }
            skip(4);
            const std::size_t length_at = at;
            skip(1);
            skip(ok ? h[length_at] : 0);   // the source's name
            skip(11 + 4 + 4);
            if (u32() == 0x80000000u) {
                skip(8);
            }
            skip(2);
            const std::uint32_t pregap = u32(), length = u32();
            skip(6);
            const std::uint32_t mode = u32();
            skip(12);
            const std::uint32_t start = u32(), total = u32();
            skip(16);
            const std::uint32_t kind = u32();
            skip(29);
            if (version != kV2) {
                skip(5);
                if (u32() == 0xffffffffu) {
                    skip(78);
                }
            }
            const std::uint32_t size = kind == 0 ? 2048 : kind == 1 ? 2336 : kind == 2 ? 2352 : 0;
            const std::uint64_t from = position + static_cast<std::uint64_t>(pregap) * size;
            if (!ok || size == 0 || length > kDiscEnd || total > 2 * kDiscEnd) {
                out.data.clear();
                out.error = damaged;
                return out;
            }
            if (mode != 0 && from < file->size) {
                out.data.push_back({name, from, size, std::min(start, kDiscEnd), static_cast<std::uint32_t>(std::min<std::uint64_t>(length, (file->size - from) / size))});
            }
            position += static_cast<std::uint64_t>(total) * size;
        }
        skip(4 + 8 + (version != kV2 ? 1 : 0));
    }
    if (out.data.empty()) {
        out.error = ok ? "it has no data track" : damaged;
    }
    // the files are in the last session's data track; those before it are sound or a stub
    if (out.data.size() > 1) {
        out.data.erase(out.data.begin(), out.data.end() - 1);
    }
    return out;
}

// One image of the files' area (.iso), or of a whole disc: where a volume descriptor is
Pieces read_image(const Files& files, const std::string& name) {
    Pieces out;
    const Files::File* file = files.find(name);
    for (const std::uint32_t first : {kHighDensity, 0u}) {
        for (const std::uint32_t size : {2048u, 2352u, 2336u}) {
            const std::uint64_t start = static_cast<std::uint64_t>(first) * size;
            if (file == nullptr || start + 17ull * size > file->size) {
                continue;
            }
            for (const std::uint32_t in_sector : {0u, 8u, 16u, 24u}) {
                if ((in_sector == 0) != (size == 2048) || (in_sector == 8) != (size == 2336)) {
                    continue;
                }
                const std::vector<std::uint8_t> head = files.read(name, start + 16ull * size + in_sector, 6);
                if (head.size() == 6 && std::memcmp(head.data(), "\1CD001", 6) == 0) {
                    out.data.push_back({name, start, size, kHighDensity, static_cast<std::uint32_t>(std::min<std::uint64_t>((file->size - start) / size, kDiscEnd))});
                    return out;
                }
            }
        }
    }
    return out;
}

std::unique_ptr<DiscImage> assemble(const Files& files, const fs::path& folder, const Pieces& pieces, std::string& error) {
    std::vector<fs::path> paths;
    std::vector<DiscImage::Track> tracks;
    for (const Piece& p : pieces.data) {
        const std::vector<std::uint8_t> head = files.read(p.file, p.offset, 16);
        tracks.push_back(track_of(p, paths.size(), head));
        paths.push_back(folder / p.file);
    }
    return DiscImage::open_tracks(std::move(paths), nullptr, std::move(tracks), error);
}

std::string trimmed(const std::uint8_t* p, std::size_t size) {
    std::string s;
    for (std::size_t k = 0; k < size && p[k] > 32 && p[k] < 127; ++k) {
        s.push_back(static_cast<char>(p[k]));
    }
    return s;
}

// Which game the disc is. `whole`: the forms that hold a whole disc, so that a file that is not there means a track that is not
int identify(std::unique_ptr<DiscImage> image, bool whole, DreamcastDisc& disc, std::string& error) {
    disc = {};
    std::uint8_t sector[2048];
    std::uint8_t area = 0;
    if (!image->tracks().empty() && image->read_sector(image->tracks().front().lba, sector) && std::memcmp(sector, "SEGA SEGAKATANA", 15) == 0) {
        disc.product = trimmed(sector + 0x40, 10);
        area = std::find(sector + 0x30, sector + 0x38, 'U') != sector + 0x38 ? 'U' : std::find(sector + 0x30, sector + 0x38, 'E') != sector + 0x38 ? 'E' : 0;
    }
    const std::vector<DiscImage::Entry> list = image->list(image->root());
    const auto file = [&](std::string_view name) {
        return std::find_if(list.begin(), list.end(), [&](const DiscImage::Entry& e) { return !e.directory && equal_nocase(e.name, name); });
    };
    const auto has = [&](std::string_view name) { return file(name) != list.end(); };
    if (disc.product.empty() && !has("1ST_READ.BIN")) {
        return -1;
    }
    const auto hawk = file("HAWK.PSX");
    bool ours = has("B1HAWK01.BMP") && hawk != list.end();
    if (ours && image->holds(*hawk)) {
        ours = hawk->size >= 2 && image->read_sector(hawk->extent, sector) && le16(sector) == 6;
    }
    if (!ours) {
        error = "this is another game's Dreamcast disc" + (disc.product.empty() ? std::string() : " (" + disc.product + ")") + ": THPS1's is the only one that can be added";
        return 0;
    }
    for (const DiscImage::Entry& e : list) {
        if (!e.directory && !image->holds(e)) {
            disc.missing.push_back(lower(e.name));
        }
    }
    if (whole && !disc.missing.empty()) {
        error = std::to_string(disc.missing.size()) + " of the disc's " + std::to_string(list.size()) + " files are not in it: a track is missing or cut short";
        return 0;
    }
    if (area == 0) {
        area = has("INTROPAL.SFD") ? 'E' : 'U';
    }
    disc.region = area == 'E' ? "Europe" : "America";
    disc.image = std::move(image);
    return 1;
}

int open_pieces(const Files& files, const fs::path& folder, const Pieces& pieces, bool whole, DreamcastDisc& disc, std::string& error) {
    if (pieces.data.empty() || !pieces.error.empty()) {
        error = pieces.error;
        return error.empty() ? -1 : 0;
    }
    std::string why;
    auto image = assemble(files, folder, pieces, why);
    if (!image) {
        const std::vector<std::uint8_t> head = files.read(pieces.data.front().file, pieces.data.front().offset, 64);
        if (std::string(head.begin(), head.end()).find("SEGA SEGAKATANA") == std::string::npos) {
            return -1;
        }
        error = why;
        return 0;
    }
    return identify(std::move(image), whole, disc, error);
}

int open_file(const fs::path& path, DreamcastDisc& disc, std::string& error) {
    const std::string name = path.filename().string(), ext = extension(name);
    if (ChdFile::is_chd(path)) {
        std::string why;
        auto chd = ChdFile::open(path, why);
        std::vector<DiscImage::Track> tracks;
        for (const ChdFile::Track& t : chd ? chd->gd_tracks() : std::vector<ChdFile::Track>{}) {
            if (t.data && t.lba >= kHighDensity) {
                tracks.push_back({0, static_cast<std::uint64_t>(t.frame) * chd->unit_bytes() + t.data_offset, chd->unit_bytes(), t.lba, t.sectors});
            }
        }
        if (tracks.empty()) {
            return -1;
        }
        auto image = DiscImage::open_tracks({}, std::move(chd), std::move(tracks), error);
        return image ? identify(std::move(image), true, disc, error) : 0;
    }
    if (ext != ".gdi" && ext != ".cue" && ext != ".cdi" && !track_extension(name)) {
        return -1;
    }
    const fs::path folder = path.parent_path();
    const Files files = files_of(folder);
    if (ext == ".gdi") {
        const Pieces pieces = read_gdi(files.text(name), files, name);
        if (pieces.data.empty() && pieces.error.empty()) {
            error = name + " names no track with files";
            return 0;
        }
        return open_pieces(files, folder, pieces, true, disc, error);
    }
    if (ext == ".cue") {
        const std::string text = files.text(name);
        const Pieces pieces = read_cue(text, files, name);
        return open_pieces(files, folder, pieces, !pieces.data.empty() && pieces.data.front().lba >= kHighDensity, disc, error);
    }
    if (ext == ".cdi") {
        return open_pieces(files, folder, read_cdi(files, name), false, disc, error);
    }
    // a track: the sheet beside it that names it, else its fellows by number, else an image by itself
    for (const char* kind : {".gdi", ".cue"}) {
        for (const Files::File& sheet : files.files) {
            if (extension(sheet.name) != kind || sheet.size > (1u << 16)) {
                continue;
            }
            const std::string text = files.text(sheet.name);
            if (lower(text).find(lower(name)) == std::string::npos) {
                continue;
            }
            const Pieces pieces = *(kind + 1) == 'g' ? read_gdi(text, files, sheet.name) : read_cue(text, files, sheet.name);
            if (const int result = open_pieces(files, folder, pieces, true, disc, error); result == 1) {
                return result;
            }
        }
    }
    std::string first_error;
    if (const int result = open_pieces(files, folder, read_loose(name, files), true, disc, first_error); result == 1) {
        return result;
    }
    std::string image_error;
    std::string unused;
    const bool track = track_number(name, unused) != 0;
    if (const int result = open_pieces(files, folder, read_image(files, name), track, disc, image_error); result == 1 || (result == 0 && first_error.empty() && error.empty())) {
        error = image_error;
        return result;
    }
    error = error.empty() ? first_error : error;
    return error.empty() ? -1 : 0;
}

bool unpacked_disc(const Files& files) { return files.find("HAWK.PSX") != nullptr && files.find("1ST_READ.BIN") != nullptr; }

}  // namespace

bool same_track_set(const fs::path& a, const fs::path& b) {
    std::string x, y;
    return a.parent_path() == b.parent_path() && track_number(a.filename().string(), x) != 0 && track_number(b.filename().string(), y) != 0 && x == y;
}

int open_dreamcast(const fs::path& path, DreamcastDisc& disc, std::string& error) {
    disc = {};
    error.clear();
    std::error_code ec;
    if (!fs::is_directory(path, ec)) {
        return fs::is_regular_file(path, ec) ? open_file(path, disc, error) : -1;
    }
    std::string refused;
    std::vector<fs::path> folders{path};
    for (fs::directory_iterator it(path, ec), end; !ec && it != end && folders.size() < 200; it.increment(ec)) {
        std::error_code skip;
        if (it->is_directory(skip)) {
            folders.push_back(it->path());
        }
    }
    std::sort(folders.begin() + 1, folders.end());
    for (const fs::path& folder : folders) {
        const Files files = files_of(folder);
        if (unpacked_disc(files)) {
            auto image = DiscImage::open_folder(folder, error);
            if (const int result = image ? identify(std::move(image), false, disc, error) : 0; result == 1) {
                return result;
            }
        }
        for (const char* kind : {".gdi", ".chd", ".cue", ".iso", ".bin", ".raw", ".img", ".cdi"}) {
            fs::path tried;
            for (const Files::File& f : files.files) {
                if (extension(f.name) != kind || (!tried.empty() && same_track_set(tried, folder / f.name))) {
                    continue;
                }
                tried = folder / f.name;
                std::string why;
                if (const int result = open_file(tried, disc, why); result == 1) {
                    error.clear();
                    return result;
                } else if (result == 0 && refused.empty()) {
                    refused = f.name + ": " + why;
                }
            }
        }
    }
    disc = {};
    error = refused;
    return refused.empty() ? -1 : 0;
}

DreamcastZip dreamcast_in_zip(const fs::path& path) {
    DreamcastZip out;
    std::string ignored;
    const auto zip = ZipArchive::open(path, ignored);
    if (!zip) {
        return out;
    }
    const auto add = [&](const std::string& folder, const std::string& name) {
        if (const ZipArchive::Entry* e = zip->find(folder + name); e != nullptr) {
            out.items.push_back({e->name, name});
            out.bytes += e->size;
        }
    };
    const auto sega = [](const Files& files, const Piece& p) {
        const std::vector<std::uint8_t> head = files.read(p.file, p.offset, 64);
        return std::string(head.begin(), head.end()).find("SEGA SEGAKATANA") != std::string::npos;
    };
    for (const char* kind : {".gdi", ".cue", "track", ".iso", ".bin", ".img", ".cdi", "files"}) {
        for (const ZipArchive::Entry& e : zip->entries()) {
            const std::string name = leaf(e.name), folder = folder_in_zip(e.name), ext = extension(name);
            if (e.directory || name.empty()) {
                continue;
            }
            const bool sheet = kind[1] == 'g' || (kind[1] == 'c' && kind[2] == 'u');
            if (sheet && ext == kind) {
                const Files files = files_of(*zip, folder);
                const Pieces pieces = ext == ".gdi" ? read_gdi(files.text(name), files, name) : read_cue(files.text(name), files, name);
                if (pieces.data.empty() || !pieces.error.empty()) {
                    out.error = pieces.error;
                    if (!out.error.empty()) {
                        return out;
                    }
                    continue;
                }
                if (!sega(files, pieces.data.front())) {
                    continue;
                }
                out.error.clear();
                out.open = "disc.gdi";
                out.sheet = std::to_string(pieces.data.size()) + "\n";
                std::map<std::string, std::string> names;   // (two tracks may be in one file)
                for (const Piece& p : pieces.data) {
                    if (names.count(p.file) == 0) {
                        const std::string to = "t" + std::to_string(names.size()) + ".bin";
                        names[p.file] = to;
                        add(folder, p.file);
                        out.items.back().name = to;
                    }
                    // (a sheet of a home-made copy may name places before the files' area: the root folder puts them right)
                    out.sheet += "3 " + std::to_string(std::max(p.lba, kHighDensity)) + " 4 " + std::to_string(p.size) + " " + names[p.file] + " " + std::to_string(p.offset) + "\n";
                }
                return out;
            }
            std::string set;
            if (std::strcmp(kind, "track") == 0 && track_number(name, set) == 3) {
                const Files files = files_of(*zip, folder);
                const Pieces pieces = read_loose(name, files);
                if (pieces.data.empty() || !sega(files, pieces.data.front())) {
                    continue;
                }
                out.error.clear();
                for (const Piece& p : pieces.data) {
                    add(folder, p.file);
                }
                out.open = pieces.data.front().file;
                return out;
            }
            if (ext == kind && ext != ".cdi" && e.size > 17 * 2048) {
                const Files files = files_of(*zip, folder);
                const std::vector<std::uint8_t> head = files.read(name, 0, 17 * 2352);
                const std::string text(head.begin(), head.end());
                if (text.find("SEGA SEGAKATANA") == std::string::npos) {
                    continue;
                }
                out.error.clear();
                add(folder, name);
                out.open = "disc" + ext;
                out.items.back().name = out.open;
                return out;
            }
            if (ext == ".cdi" && ext == kind) {   // its list is at its end
                out.error.clear();
                add(folder, name);
                out.open = "disc.cdi";
                out.items.back().name = out.open;
                return out;
            }
            if (std::strcmp(kind, "files") == 0 && equal_nocase(name, "HAWK.PSX") && zip->find(folder + "1ST_READ.BIN") != nullptr) {
                out.error.clear();
                add(folder, name);
                for (const Files::File& f : files_of(*zip, folder).files) {
                    if (!equal_nocase(f.name, name)) {
                        add(folder, f.name);
                    }
                }
                return out;
            }
        }
    }
    return out;
}

bool open_dreamcast_zip(const fs::path& path, const DreamcastZip& plan, const fs::path& folder, DreamcastDisc& disc, const std::function<bool()>& progress, std::string& error) {
    if (plan.items.empty()) {
        error = plan.error.empty() ? "no Dreamcast disc in " + path.filename().string() : plan.error;
        return false;
    }
    const auto zip = ZipArchive::open(path, error);
    if (!zip) {
        return false;
    }
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder, ec);
    if (!plan.sheet.empty()) {
        std::ofstream(folder / plan.open, std::ios::binary) << plan.sheet;
    }
    bool stopped = false;
    for (std::size_t k = 0; k < plan.items.size(); ++k) {
        const ZipArchive::Entry* entry = zip->find(plan.items[k].entry);
        const std::string name = leaf(plan.items[k].name);   // (never a path from the zip)
        if (entry == nullptr || name.empty() || name == "." || name == "..") {
            error = "cannot unpack " + plan.items[k].entry;
            return false;
        }
        const bool ok = zip->extract(*entry, folder / name, [&](std::uint64_t) {
            stopped = stopped || (progress && !progress());
            return !stopped;
        }, error);
        if (stopped) {
            error = "stopped";
            return false;
        }
        if (!ok) {
            error = "cannot unpack " + plan.items[k].entry + (error.empty() ? "" : ": " + error);
            return false;
        }
        if (k == 0 && !plan.open.empty() && plan.items.size() > 1) {   // the volume is there: another game's disc is refused before the gigabyte that follows
            DreamcastDisc first;
            std::string why;
            Files files = files_of(folder);
            if (open_pieces(files, folder, read_image(files, name), false, first, why) == 0) {
                error = why;
                return false;
            }
        }
    }
    const int result = open_dreamcast(plan.open.empty() ? folder : folder / plan.open, disc, error);
    if (result != 1 && error.empty()) {
        error = "no Dreamcast disc in " + path.filename().string();
    }
    return result == 1;
}

}  // namespace thpsource2
